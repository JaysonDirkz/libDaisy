// USB Audio Class 1.0 device on top of ST's USB device core. See usb_audio.h for the overview.
//
// Threading: everything here runs in the USB interrupt, except the FIFO ends used by the audio callback
// (ReadPlayback, WriteRecord, OnAudioBlock) and Init/Start/SetLayout (main). The FIFOs are
// single-producer/single-consumer.
#include "hid/usb_audio.h"

#include <initializer_list>
#include <string.h>

#include "stm32h7xx_hal.h"
#include "usbd_core.h"
#include "usbd_ctlreq.h"
#include "usbd_ioreq.h"

extern "C"
{
    extern USBD_HandleTypeDef hUsbDeviceFS;    // hid/usb.cpp (also has the IRQ handlers)
    extern PCD_HandleTypeDef  hpcd_USB_OTG_FS; // usbd/usbd_conf.c
}

using namespace daisy;

namespace
{
constexpr uint32_t kFramesPerMs = UsbAudio::kFramesPerMs;
constexpr uint32_t kSampleRate  = UsbAudio::kSampleRate;
constexpr uint32_t kMaxCh       = UsbAudio::kMaxChannels;

// =================================================================================================
// FIFO: lock-free ring of interleaved int16 frames. w/r are free-running frame counters; only the
// producer moves w, only the consumer moves r.
// =================================================================================================
constexpr uint32_t kFifoFrames = 512;
constexpr uint32_t kFifoTarget = 112; // frames buffered (≈2.3 ms) besides the packet/block being moved
constexpr uint32_t kFifoHigh   = 240; // above this: re-centre

struct Fifo
{
    int16_t           buf[kFifoFrames * kMaxCh];
    uint32_t          ch = 1;
    volatile uint32_t w = 0, r = 0, underruns = 0;
    bool              primed = false; // consumer only

    void Reset(uint32_t channels)
    {
        ch = channels;
        w = r  = 0;
        primed = false;
    }

    // Producer. Drops the frames that don't fit.
    void Write(const int16_t *src, uint32_t frames)
    {
        uint32_t wi = w, room = kFifoFrames - (wi - r);
        if(frames > room)
            frames = room;
        for(uint32_t i = 0; i < frames; i++)
            memcpy(&buf[((wi + i) & (kFifoFrames - 1)) * ch], src + i * ch, ch * sizeof(int16_t));
        __asm volatile("dmb" ::: "memory");
        w = wi + frames;
    }

    // Consumer. Keeps the fill around kFifoTarget. Starts (and restarts after an underrun) only once
    // kFifoTarget frames are buffered; until then returns false with silence in dst. On overrun it skips
    // ahead. `underruns` counts real dropouts, not the time the producer is idle.
    bool Read(int16_t *dst, uint32_t frames)
    {
        uint32_t wi = w, ri = r, fill = wi - ri;
        if(fill > kFifoHigh)
        {
            ri   = wi - kFifoTarget; // too much buffered: skip ahead
            fill = kFifoTarget;
        }
        if(!primed && fill >= kFifoTarget)
            primed = true;
        if(!primed || fill < frames)
        {
            memset(dst, 0, frames * ch * sizeof(int16_t));
            if(primed)
            {
                primed = false; // keep what's there and refill up to kFifoTarget
                underruns++;
            }
            return false;
        }
        for(uint32_t i = 0; i < frames; i++)
            memcpy(dst + i * ch, &buf[((ri + i) & (kFifoFrames - 1)) * ch], ch * sizeof(int16_t));
        __asm volatile("dmb" ::: "memory");
        r = ri + frames;
        return true;
    }

    // Consumer: drop everything that's buffered except kFifoTarget frames.
    void Recenter()
    {
        uint32_t wi = w;
        if(wi - r > kFifoTarget)
            r = wi - kFifoTarget;
    }
};

Fifo out_fifo; // USB -> audio callback
Fifo in_fifo;  // audio callback -> USB

// =================================================================================================
// Clock lock: trims PLL3's fractional divider so the audio clock follows the USB SOF.
// HSE 16 MHz / M 6 = 2.6667 MHz; x (N + FRACN/8192); / P 16 = SAI MCLK (256 x 48 kHz x 4 = 49.152 MHz).
// 49.152 MHz * 16 * 6 / 16 MHz = 294.912 -> N = 294, FRACN = 0.912 * 8192 = 7471.
// =================================================================================================
namespace clk
{
constexpr uint32_t kN          = 294;
constexpr int32_t  kFracCenter = 7471;
constexpr float    kPpmPerLsb  = 1e6f / (8192.f * 294.912f); // ≈ 0.414 ppm

// PI loop on the phase error e (frames). The error drifts at 0.048 frames/s per ppm, so with
// Kp, Ki below the loop has ≈0.2 Hz bandwidth and ζ ≈ 0.7.
constexpr float kKp     = 36.f;   // ppm per frame
constexpr float kKi     = 33.f;   // ppm per frame-second
constexpr float kDt     = 0.001f; // SOF period
constexpr float kMaxPpm = 290.f;  // FRACN range above the centre is only ≈ +298 ppm
constexpr float kRelock = 200.f;  // frames: start over beyond this

bool              enabled      = false;
volatile uint32_t audio_frames = 0; // frames processed by the audio callback
volatile uint32_t audio_ts     = 0; // DWT cycle count at the last callback
volatile uint32_t block        = 48;

bool     have_ref = false;
uint32_t last_fn = 0, last_sof_ts = 0;
uint32_t usb_frames = 0; // in 1 ms frames
uint32_t offset_i   = 0; // phase reference: integer and fractional frames
float    offset_f = 0, integ = 0, err = 0, ppm = 0;
uint32_t fracn = kFracCenter, relocks = 0, good = 0;

void WriteFracn(uint32_t f)
{
    RCC->PLLCFGR &= ~RCC_PLLCFGR_PLL3FRACEN;
    RCC->PLL3FRACR = (f << RCC_PLL3FRACR_FRACN3_Pos) & RCC_PLL3FRACR_FRACN3_Msk;
    RCC->PLLCFGR |= RCC_PLLCFGR_PLL3FRACEN; // latched on the 0 -> 1 edge
}

void Init()
{
    enabled = true;

    // Cycle counter for sub-block timing.
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->LAR    = 0xC5ACCE55; // unlock (needed on Cortex-M7)
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    // N can only change with the PLL off. Nothing uses PLL3 yet (audio not started).
    RCC->CR &= ~RCC_CR_PLL3ON;
    while(RCC->CR & RCC_CR_PLL3RDY) {}
    RCC->PLL3DIVR = (RCC->PLL3DIVR & ~RCC_PLL3DIVR_N3) | ((kN - 1) << RCC_PLL3DIVR_N3_Pos);
    WriteFracn(kFracCenter);
    RCC->CR |= RCC_CR_PLL3ON;
    while(!(RCC->CR & RCC_CR_PLL3RDY)) {}
}

void OnAudioBlock(size_t frames)
{
    block = frames;
    audio_frames += frames;
    audio_ts = DWT->CYCCNT;
}

void OnSof(uint32_t fn)
{
    const uint32_t now        = DWT->CYCCNT;
    const uint32_t cyc_per_ms = SystemCoreClock / 1000;

    // Audio position right now, interpolated inside the current block.
    uint32_t af = audio_frames, ats = audio_ts;
    float    frac = (float)(now - ats) * ((float)kSampleRate / (float)SystemCoreClock);
    if(frac > (float)block)
        frac = (float)block;

    // USB position, from the frame number (survives missed SOF interrupts). A gap > 4 ms (suspend,
    // replug) or the very first SOF: take a new phase reference but keep the frequency trim.
    if(!have_ref || (now - last_sof_ts) > 4 * cyc_per_ms)
    {
        have_ref    = true;
        usb_frames  = 0;
        offset_i    = af;
        offset_f    = frac;
        last_fn     = fn;
        last_sof_ts = now;
        good        = 0;
        relocks++;
        return;
    }
    usb_frames += (fn - last_fn) & 0x7FF;
    last_fn     = fn;
    last_sof_ts = now;

    // Error in frames; integer part via wrapping arithmetic so the counters may overflow.
    int32_t d = (int32_t)(af - usb_frames * kFramesPerMs - offset_i);
    err       = (float)d + frac - offset_f;

    if(err > kRelock || err < -kRelock)
    {
        have_ref = false;
        return;
    }

    // err > 0: audio is ahead -> slow PLL3 down.
    integ -= kKi * err * kDt;
    if(integ > kMaxPpm)
        integ = kMaxPpm;
    if(integ < -kMaxPpm)
        integ = -kMaxPpm;
    ppm = integ - kKp * err;
    if(ppm > kMaxPpm)
        ppm = kMaxPpm;
    if(ppm < -kMaxPpm)
        ppm = -kMaxPpm;

    int32_t f = kFracCenter + (int32_t)(ppm / kPpmPerLsb + (ppm >= 0 ? 0.5f : -0.5f));
    if(f < 0)
        f = 0;
    if(f > 8191)
        f = 8191;
    if((uint32_t)f != fracn)
    {
        fracn = (uint32_t)f;
        WriteFracn(fracn);
    }

    if(err < 2.f && err > -2.f)
    {
        if(good < 100000)
            good++;
    }
    else
        good = 0;
}
} // namespace clk

// =================================================================================================
// USB device
// =================================================================================================
constexpr uint16_t kBcdDevice = 0x0100;
constexpr char     kDescRev   = 'b'; // in the serial number; bump when the descriptors change

constexpr uint8_t kEpOut = 0x01;
constexpr uint8_t kEpIn  = 0x81;

constexpr uint8_t kItfControl = 0, kItfOut = 1, kItfIn = 2;

inline uint8_t LO(uint32_t x) { return (uint8_t)(x & 0xFF); }
inline uint8_t HI(uint32_t x) { return (uint8_t)((x >> 8) & 0xFF); }

UsbAudio::Config cfg;
volatile bool    paused = true; // audio side does nothing while the layout changes

uint32_t OutPacket() { return kFramesPerMs * cfg.out_channels * 2; } // bytes per 1 ms
uint32_t InPacket() { return kFramesPerMs * cfg.in_channels * 2; }

uint16_t ChannelConfig(uint32_t ch)
{
    // Predefined speaker positions so Windows picks a sane layout; others: "no spatial info".
    return ch == 2 ? 0x0003    // L R
           : ch == 4 ? 0x0033  // quad: L R BL BR
           : ch == 6 ? 0x003F  // 5.1
           : ch == 8 ? 0x063F  // 7.1
                     : 0x0000;
}

// ---- descriptors ----
alignas(4) uint8_t device_desc[USB_LEN_DEV_DESC];

constexpr uint16_t kAcLen    = 10 + 12 + 9 + 12 + 9; // header + IT1 + OT2 + IT3 + OT4
constexpr uint16_t kAsLen    = 9 + 9 + 7 + 11 + 9 + 7;
constexpr uint16_t kTotalLen = 9 + 9 + kAcLen + 2 * kAsLen;
alignas(4) uint8_t config_desc[kTotalLen];

alignas(4) uint8_t qualifier_desc[10] = {10, USB_DESC_TYPE_DEVICE_QUALIFIER, 0x00, 0x02, 0, 0, 0, 0x40, 1, 0};
alignas(4) uint8_t langid_desc[4]     = {4, USB_DESC_TYPE_STRING, 0x09, 0x04};
alignas(4) uint8_t str_buf[USBD_MAX_STR_DESC_SIZ];

char serial[21]; // 12 hex digits from the chip's unique ID + "-<out>x<in>" + revision

struct DescWriter
{
    uint8_t *p;
    void     B(std::initializer_list<uint8_t> bytes)
    {
        for(uint8_t b : bytes)
            *p++ = b;
    }
};

void BuildDescriptors()
{
    const uint8_t out_ch = cfg.out_channels, in_ch = cfg.in_channels;
    const uint32_t outp = OutPacket(), inp = InPacket();

    DescWriter d{device_desc};
    d.B({USB_LEN_DEV_DESC, USB_DESC_TYPE_DEVICE, 0x00, 0x02, // bcdUSB 2.00
         0x00, 0x00, 0x00,                                   // class defined per interface
         USB_MAX_EP0_SIZE, LO(cfg.vid), HI(cfg.vid), LO(cfg.pid), HI(cfg.pid), LO(kBcdDevice), HI(kBcdDevice),
         USBD_IDX_MFC_STR, USBD_IDX_PRODUCT_STR, USBD_IDX_SERIAL_STR, 1});

    DescWriter c{config_desc};
    // Configuration: 3 interfaces, bus powered, 500 mA
    c.B({9, USB_DESC_TYPE_CONFIGURATION, LO(kTotalLen), HI(kTotalLen), 3, 1, 0, 0x80, 250});

    // Interface 0: AudioControl
    c.B({9, USB_DESC_TYPE_INTERFACE, kItfControl, 0, 0, 0x01 /*audio*/, 0x01 /*control*/, 0x00, 0});
    // CS AC header: bcdADC 1.00, 2 streaming interfaces
    c.B({10, 0x24, 0x01, 0x00, 0x01, LO(kAcLen), HI(kAcLen), 2, kItfOut, kItfIn});
    // IT 1: USB streaming (from host)
    c.B({12, 0x24, 0x02, 1, 0x01, 0x01, 0, out_ch, LO(ChannelConfig(out_ch)), HI(ChannelConfig(out_ch)), 0, 0});
    // OT 2: speaker, source IT 1
    c.B({9, 0x24, 0x03, 2, 0x01, 0x03, 0, 1, 0});
    // IT 3: line input (not "microphone": Windows runs mic processing on multichannel mics and its
    // shared-mode capture then returned only silence), no spatial channel layout
    c.B({12, 0x24, 0x02, 3, 0x03, 0x06, 0, in_ch, 0x00, 0x00, 0, 0});
    // OT 4: USB streaming (to host), source IT 3
    c.B({9, 0x24, 0x03, 4, 0x01, 0x01, 0, 3, 0});

    // Interface 1: playback. alt 0 = zero bandwidth, alt 1 = streaming
    c.B({9, USB_DESC_TYPE_INTERFACE, kItfOut, 0, 0, 0x01, 0x02 /*streaming*/, 0x00, 0});
    c.B({9, USB_DESC_TYPE_INTERFACE, kItfOut, 1, 1, 0x01, 0x02, 0x00, 0});
    c.B({7, 0x24, 0x01, 1 /*terminal link IT 1*/, 1 /*delay*/, 0x01, 0x00 /*PCM*/});
    c.B({11, 0x24, 0x02, 0x01 /*type I*/, out_ch, 2 /*bytes*/, 16 /*bits*/, 1, LO(kSampleRate), HI(kSampleRate),
         (uint8_t)(kSampleRate >> 16)});
    c.B({9, USB_DESC_TYPE_ENDPOINT, kEpOut, 0x0D /*iso, synchronous*/, LO(outp), HI(outp), 1, 0, 0});
    c.B({7, 0x25, 0x01, 0x00, 0x00, 0x00, 0x00});

    // Interface 2: record
    c.B({9, USB_DESC_TYPE_INTERFACE, kItfIn, 0, 0, 0x01, 0x02, 0x00, 0});
    c.B({9, USB_DESC_TYPE_INTERFACE, kItfIn, 1, 1, 0x01, 0x02, 0x00, 0});
    c.B({7, 0x24, 0x01, 4 /*terminal link OT 4*/, 1, 0x01, 0x00});
    c.B({11, 0x24, 0x02, 0x01, in_ch, 2, 16, 1, LO(kSampleRate), HI(kSampleRate), (uint8_t)(kSampleRate >> 16)});
    c.B({9, USB_DESC_TYPE_ENDPOINT, kEpIn, 0x0D, LO(inp), HI(inp), 1, 0, 0});
    c.B({7, 0x25, 0x01, 0x00, 0x00, 0x00, 0x00});

    // Serial: chip ID + layout (Windows caches endpoints per serial, so a new layout gets a fresh device)
    const volatile uint32_t *uid = (const volatile uint32_t *)UID_BASE;
    uint32_t                 id = uid[0] ^ uid[2], id2 = uid[1];
    const char              *hex = "0123456789ABCDEF";
    for(int i = 0; i < 8; i++)
        serial[i] = hex[(id >> (28 - 4 * i)) & 0xF];
    for(int i = 0; i < 4; i++)
        serial[8 + i] = hex[(id2 >> (12 - 4 * i)) & 0xF];
    serial[12] = '-';
    serial[13] = (char)('0' + out_ch / 10);
    serial[14] = (char)('0' + out_ch % 10);
    serial[15] = 'x';
    serial[16] = (char)('0' + in_ch / 10);
    serial[17] = (char)('0' + in_ch % 10);
    serial[18] = kDescRev;
    serial[19] = 0;
}

uint8_t *StrDesc(const char *s, uint16_t *len)
{
    USBD_GetString((uint8_t *)s, str_buf, len);
    return str_buf;
}

uint8_t *GetDeviceDesc(USBD_SpeedTypeDef, uint16_t *len)
{
    *len = sizeof(device_desc);
    return device_desc;
}
uint8_t *GetLangIdDesc(USBD_SpeedTypeDef, uint16_t *len)
{
    *len = sizeof(langid_desc);
    return langid_desc;
}
uint8_t *GetMfcDesc(USBD_SpeedTypeDef, uint16_t *len) { return StrDesc(cfg.manufacturer, len); }
uint8_t *GetProductDesc(USBD_SpeedTypeDef, uint16_t *len) { return StrDesc(cfg.product, len); }
uint8_t *GetSerialDesc(USBD_SpeedTypeDef, uint16_t *len) { return StrDesc(serial, len); }
uint8_t *GetConfigDescStr(USBD_SpeedTypeDef, uint16_t *len) { return StrDesc("Audio", len); }
uint8_t *GetInterfaceDescStr(USBD_SpeedTypeDef, uint16_t *len) { return StrDesc("Audio", len); }

USBD_DescriptorsTypeDef desc_cb = {
    GetDeviceDesc,
    GetLangIdDesc,
    GetMfcDesc,
    GetProductDesc,
    GetSerialDesc,
    GetConfigDescStr,
    GetInterfaceDescStr,
#if(USBD_LPM_ENABLED == 1)
    nullptr,
#endif
};

// ---- state ----
volatile uint8_t alt_out = 0, alt_in = 0;
alignas(4) uint8_t out_pkt[kFramesPerMs * kMaxCh * 2 + 4];
alignas(4) int16_t in_pkt[kFramesPerMs * kMaxCh];
alignas(4) uint8_t ctrl_buf[8];
uint32_t           in_idle   = 0; // SOFs since the IN endpoint was last armed
volatile uint32_t  in_stalls = 0; // times a stuck IN packet was flushed

// Register access for EP1 of USB_OTG_FS (the HAL macros need a local USBx_BASE).
constexpr uint32_t            kBase = USB_OTG_FS_PERIPH_BASE;
inline USB_OTG_DeviceTypeDef *Dev() { return (USB_OTG_DeviceTypeDef *)(kBase + USB_OTG_DEVICE_BASE); }
inline USB_OTG_INEndpointTypeDef *InEp1()
{
    return (USB_OTG_INEndpointTypeDef *)(kBase + USB_OTG_IN_ENDPOINT_BASE + 1 * USB_OTG_EP_REG_SIZE);
}

void SendIn(USBD_HandleTypeDef *pdev)
{
    in_fifo.Read(in_pkt, kFramesPerMs);
    USBD_LL_Transmit(pdev, kEpIn, (uint8_t *)in_pkt, InPacket());
    in_idle = 0;
}

// Disable EP1 IN (if enabled) and flush its TX FIFO.
void StopIn()
{
    USB_OTG_INEndpointTypeDef *ep = InEp1();
    if(ep->DIEPCTL & USB_OTG_DIEPCTL_EPENA)
    {
        ep->DIEPCTL |= USB_OTG_DIEPCTL_SNAK;
        for(int i = 0; i < 2000 && !(ep->DIEPINT & USB_OTG_DIEPINT_INEPNE); i++) {}
        ep->DIEPCTL |= USB_OTG_DIEPCTL_EPDIS | USB_OTG_DIEPCTL_SNAK;
        for(int i = 0; i < 2000 && !(ep->DIEPINT & USB_OTG_DIEPINT_EPDISD); i++) {}
        ep->DIEPINT = USB_OTG_DIEPINT_EPDISD | USB_OTG_DIEPINT_INEPNE;
    }
    USB_FlushTxFifo(USB_OTG_FS, 1);
    in_stalls++;
}

// 50 consecutive packets with kMagic1/kMagic2 on playback channels 1+2 = reboot into DFU.
volatile bool bootloader_req = false;
uint32_t      magic_run      = 0;
void          CheckMagic(const int16_t *p, uint32_t frames)
{
    const uint32_t ch = cfg.out_channels;
    bool           ok = frames == kFramesPerMs;
    for(uint32_t i = 0; ok && i < frames; i++)
        ok = p[i * ch] == UsbAudio::kMagic1 && (ch < 2 || p[i * ch + 1] == UsbAudio::kMagic2);
    magic_run = ok ? magic_run + 1 : 0;
    if(magic_run >= 50)
        bootloader_req = true;
}

void SetAltOut(USBD_HandleTypeDef *pdev, uint8_t alt)
{
    if(alt_out)
    {
        USBD_LL_FlushEP(pdev, kEpOut);
        USBD_LL_CloseEP(pdev, kEpOut);
        pdev->ep_out[kEpOut & 0xF].is_used = 0;
    }
    alt_out = alt;
    if(alt)
    {
        USBD_LL_OpenEP(pdev, kEpOut, USBD_EP_TYPE_ISOC, OutPacket());
        pdev->ep_out[kEpOut & 0xF].is_used = 1;
        USBD_LL_PrepareReceive(pdev, kEpOut, out_pkt, OutPacket());
    }
}

void SetAltIn(USBD_HandleTypeDef *pdev, uint8_t alt)
{
    if(alt_in)
    {
        USBD_LL_FlushEP(pdev, kEpIn);
        USBD_LL_CloseEP(pdev, kEpIn);
        pdev->ep_in[kEpIn & 0xF].is_used = 0;
    }
    alt_in = alt;
    if(alt)
    {
        USBD_LL_OpenEP(pdev, kEpIn, USBD_EP_TYPE_ISOC, InPacket());
        pdev->ep_in[kEpIn & 0xF].is_used = 1;
        USBD_LL_FlushEP(pdev, kEpIn);
        in_fifo.Recenter();
        SendIn(pdev);
    }
}

// ---- class callbacks ----
uint8_t ClassInit(USBD_HandleTypeDef *, uint8_t)
{
    alt_out = alt_in = 0;
    return USBD_OK;
}

uint8_t ClassDeInit(USBD_HandleTypeDef *pdev, uint8_t)
{
    SetAltOut(pdev, 0);
    SetAltIn(pdev, 0);
    return USBD_OK;
}

uint8_t ClassSetup(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req)
{
    const uint8_t recipient = req->bmRequest & 0x1F; // 1 = interface, 2 = endpoint
    switch(req->bmRequest & USB_REQ_TYPE_MASK)
    {
        case USB_REQ_TYPE_CLASS:
            if(req->bRequest == 0x01) // SET_CUR (e.g. sampling frequency): accept and ignore
            {
                if(req->wLength)
                    USBD_CtlPrepareRx(
                        pdev, ctrl_buf, req->wLength < sizeof(ctrl_buf) ? req->wLength : sizeof(ctrl_buf));
                else if(recipient == 2)
                    USBD_CtlSendStatus(pdev); // the core only sends this for interface requests
                return USBD_OK;
            }
            if((req->bRequest & 0x80) && recipient == 2 && HI(req->wValue) == 0x01) // GET_xxx SAMPLING_FREQ
            {
                ctrl_buf[0] = LO(kSampleRate);
                ctrl_buf[1] = HI(kSampleRate);
                ctrl_buf[2] = (uint8_t)(kSampleRate >> 16);
                USBD_CtlSendData(pdev, ctrl_buf, req->wLength < 3 ? req->wLength : 3);
                return USBD_OK;
            }
            USBD_CtlError(pdev, req);
            return USBD_FAIL;

        case USB_REQ_TYPE_STANDARD:
            switch(req->bRequest)
            {
                case USB_REQ_GET_STATUS:
                    ctrl_buf[0] = ctrl_buf[1] = 0;
                    USBD_CtlSendData(pdev, ctrl_buf, 2);
                    return USBD_OK;
                case USB_REQ_GET_INTERFACE:
                    ctrl_buf[0] = LO(req->wIndex) == kItfOut  ? alt_out
                                  : LO(req->wIndex) == kItfIn ? alt_in
                                                              : 0;
                    USBD_CtlSendData(pdev, ctrl_buf, 1);
                    return USBD_OK;
                case USB_REQ_SET_INTERFACE:
                {
                    uint8_t itf = LO(req->wIndex), alt = LO(req->wValue);
                    if(pdev->dev_state == USBD_STATE_CONFIGURED && alt <= 1)
                    {
                        if(itf == kItfOut)
                            SetAltOut(pdev, alt);
                        else if(itf == kItfIn)
                            SetAltIn(pdev, alt);
                        else if(alt != 0)
                            break;
                        return USBD_OK;
                    }
                    break;
                }
                case USB_REQ_CLEAR_FEATURE: return USBD_OK;
                default: break;
            }
            USBD_CtlError(pdev, req);
            return USBD_FAIL;

        default: USBD_CtlError(pdev, req); return USBD_FAIL;
    }
}

uint8_t ClassEP0RxReady(USBD_HandleTypeDef *) { return USBD_OK; }

uint8_t ClassDataIn(USBD_HandleTypeDef *pdev, uint8_t epnum)
{
    if(epnum == (kEpIn & 0x7F) && alt_in)
        SendIn(pdev); // goes out in the next frame
    return USBD_OK;
}

uint8_t ClassDataOut(USBD_HandleTypeDef *pdev, uint8_t epnum)
{
    if(epnum == kEpOut && alt_out)
    {
        uint32_t n = USBD_LL_GetRxDataSize(pdev, epnum) / (cfg.out_channels * 2);
        if(cfg.dfu_magic)
            CheckMagic((const int16_t *)out_pkt, n);
        out_fifo.Write((const int16_t *)out_pkt, n);
        USBD_LL_PrepareReceive(pdev, kEpOut, out_pkt, OutPacket());
    }
    return USBD_OK;
}

uint8_t ClassSOF(USBD_HandleTypeDef *pdev)
{
    uint32_t fn = (Dev()->DSTS & USB_OTG_DSTS_FNSOF) >> USB_OTG_DSTS_FNSOF_Pos;
    if(clk::enabled)
        clk::OnSof(fn & 0x7FF);

    // A packet is armed in frame N for frame N+1 (DataIn). If the host didn't fetch it in N+1 (e.g. the
    // first packet after SET_INTERFACE, before the host starts polling), the OTG core keeps it stuck in
    // the FIFO; ST's core doesn't forward "incomplete ISO IN". So at the SOF of N+2: disable the endpoint,
    // flush its FIFO and arm a fresh packet (for N+3).
    if(alt_in && ++in_idle >= 2)
    {
        StopIn();
        SendIn(pdev);
    }
    return USBD_OK;
}

uint8_t ClassIsoInIncomplete(USBD_HandleTypeDef *, uint8_t) { return USBD_OK; }
// The HAL since v9 disables the endpoint when the host skips a packet: arm it again, or playback stays silent.
uint8_t ClassIsoOutIncomplete(USBD_HandleTypeDef *pdev, uint8_t epnum)
{
    if(epnum == kEpOut && alt_out)
        USBD_LL_PrepareReceive(pdev, kEpOut, out_pkt, OutPacket());
    return USBD_OK;
}

uint8_t *GetCfgDesc(uint16_t *len)
{
    *len = sizeof(config_desc);
    return config_desc;
}
uint8_t *GetQualifierDesc(uint16_t *len)
{
    *len = sizeof(qualifier_desc);
    return qualifier_desc;
}

#if(USBD_SUPPORT_USER_STRING == 1U)
uint8_t *GetUsrStr(USBD_HandleTypeDef *pdev, uint8_t, uint16_t *len)
{
    // e.g. Windows' 0xEE "MS OS descriptor" probe: we have none -> stall (the core would otherwise hang).
    USBD_LL_StallEP(pdev, 0x80);
    USBD_LL_StallEP(pdev, 0x00);
    *len = 0;
    return nullptr;
}
#endif

USBD_ClassTypeDef audio_class = {
    ClassInit,
    ClassDeInit,
    ClassSetup,
    nullptr,
    ClassEP0RxReady,
    ClassDataIn,
    ClassDataOut,
    ClassSOF,
    ClassIsoInIncomplete,
    ClassIsoOutIncomplete,
    GetCfgDesc,
    GetCfgDesc,
    GetCfgDesc,
    GetQualifierDesc,
#if(USBD_SUPPORT_USER_STRING == 1U)
    GetUsrStr,
#endif
};

bool ValidLayout(uint8_t out_ch, uint8_t in_ch)
{
    return out_ch >= 1 && in_ch >= 1 && out_ch <= kMaxCh && in_ch <= kMaxCh
           && out_ch + in_ch <= UsbAudio::kMaxTotalChannels;
}

void ApplyLayout(uint8_t out_ch, uint8_t in_ch)
{
    cfg.out_channels = out_ch;
    cfg.in_channels  = in_ch;
    out_fifo.Reset(out_ch);
    in_fifo.Reset(in_ch);
    BuildDescriptors();
}

bool started = false;
} // namespace

// =================================================================================================
// Public API
// =================================================================================================
UsbAudio::Result UsbAudio::Init(const Config &config)
{
    if(!ValidLayout(config.out_channels, config.in_channels))
        return Result::ERR;
    paused = true;
    cfg    = config;
    ApplyLayout(config.out_channels, config.in_channels);
    if(cfg.lock_clock)
        clk::Init();
    paused = false;
    return Result::OK;
}

void UsbAudio::Start()
{
    if(started)
        return;
    started = true;
    USBD_Init(&hUsbDeviceFS, &desc_cb, DEVICE_FS);
    USBD_RegisterClass(&hUsbDeviceFS, &audio_class);

    // USBD_LL_Init sizes the FIFOs for CDC. OTG_FS has 4 KB (1024 words):
    // RX 512 words (incl. an iso OUT packet of up to 768 bytes), EP0 TX 64, EP1 TX 256 (one iso IN packet).
    HAL_PCDEx_SetRxFiFo(&hpcd_USB_OTG_FS, 0x200);
    HAL_PCDEx_SetTxFiFo(&hpcd_USB_OTG_FS, 0, 0x40);
    HAL_PCDEx_SetTxFiFo(&hpcd_USB_OTG_FS, 1, 0x100);

    // SOF interrupt (off by default): drives the clock lock and the stuck-IN recovery.
    hpcd_USB_OTG_FS.Init.Sof_enable = ENABLE;
    USB_OTG_FS->GINTMSK |= USB_OTG_GINTMSK_SOFM;

    USBD_Start(&hUsbDeviceFS);
}

UsbAudio::Result UsbAudio::SetLayout(uint8_t out_channels, uint8_t in_channels)
{
    if(!ValidLayout(out_channels, in_channels))
        return Result::ERR;
    if(out_channels == cfg.out_channels && in_channels == cfg.in_channels)
        return Result::OK;
    paused = true;
    if(started)
        USBD_Stop(&hUsbDeviceFS); // closes the endpoints (ClassDeInit) and disconnects
    HAL_Delay(5);                 // let a running audio callback finish with the old layout
    ApplyLayout(out_channels, in_channels);
    paused = false;
    if(started)
    {
        HAL_Delay(500); // long enough for the host to notice the disconnect
        USBD_Start(&hUsbDeviceFS);
    }
    return Result::OK;
}

uint8_t UsbAudio::OutChannels() const { return cfg.out_channels; }
uint8_t UsbAudio::InChannels() const { return cfg.in_channels; }

void UsbAudio::OnAudioBlock(size_t frames)
{
    if(clk::enabled)
        clk::OnAudioBlock(frames);
}

bool UsbAudio::ReadPlayback(float *const *dst, size_t frames)
{
    static int16_t tmp[kFramesPerMs * kMaxCh];
    const uint32_t ch = cfg.out_channels;
    bool           ok = true;
    for(size_t done = 0; done < frames;)
    {
        uint32_t n = frames - done < kFramesPerMs ? frames - done : kFramesPerMs;
        if(paused)
        {
            memset(tmp, 0, sizeof(tmp));
            ok = false;
        }
        else if(!out_fifo.Read(tmp, n))
            ok = false;
        for(uint32_t c = 0; c < ch; c++)
        {
            float *o = dst[c];
            if(!o)
                continue;
            for(uint32_t i = 0; i < n; i++)
                o[done + i] = tmp[i * ch + c] * (1.f / 32768.f);
        }
        done += n;
    }
    return ok;
}

void UsbAudio::WriteRecord(const float *const *src, size_t frames)
{
    if(paused)
        return;
    static int16_t tmp[kFramesPerMs * kMaxCh];
    const uint32_t ch = cfg.in_channels;
    for(size_t done = 0; done < frames;)
    {
        uint32_t n = frames - done < kFramesPerMs ? frames - done : kFramesPerMs;
        for(uint32_t c = 0; c < ch; c++)
        {
            const float *x = src[c];
            for(uint32_t i = 0; i < n; i++)
                tmp[i * ch + c] = x ? (int16_t)__SSAT((int32_t)(x[done + i] * 32768.f), 16) : 0;
        }
        in_fifo.Write(tmp, n);
        done += n;
    }
}

bool UsbAudio::OutStreaming() const { return alt_out != 0; }
bool UsbAudio::InStreaming() const { return alt_in != 0; }
bool UsbAudio::BootloaderRequested() const { return bootloader_req; }

UsbAudio::ClockStatus UsbAudio::GetClockStatus() const
{
    ClockStatus s;
    s.locked  = clk::good > 2000;
    s.error   = clk::err;
    s.ppm     = clk::ppm;
    s.fracn   = clk::fracn;
    s.relocks = clk::relocks;
    return s;
}

UsbAudio::Stats UsbAudio::GetStats() const
{
    Stats s;
    s.out_underruns = out_fifo.underruns;
    s.in_underruns  = in_fifo.underruns;
    s.in_restarts   = in_stalls;
    return s;
}
