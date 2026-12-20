#pragma once
#ifndef DSY_HID_USB_AUDIO_H
#define DSY_HID_USB_AUDIO_H
#include <stddef.h>
#include <stdint.h>

namespace daisy
{
/** @brief Class-compliant USB audio interface (USB Audio Class 1.0, no driver needed) on the
 *  Seed's micro-USB port (USB_OTG_FS).
 *
 *  - 48 kHz, 16 bit, isochronous *synchronous* endpoints. The audio clock (PLL3, which drives SAI1
 *    and SAI2) is locked to the host's 1 kHz USB SOF, so the host always sends and receives exactly
 *    48 frames per USB frame: no feedback endpoint, no resampling. Side effect: the sample rate is
 *    exactly 48000 Hz (libDaisy's default PLL3 setting gives 48014 Hz).
 *  - The channel layout (playback and record channel count) is a setting: Config at Init, or
 *    SetLayout() at run time, which makes the device re-enumerate.
 *  - The serial number holds the chip's unique ID plus the layout (e.g. "330236195116-04x06b"), so
 *    several units can be told apart and Windows treats every layout as a new device (it caches
 *    endpoint formats per serial number).
 *
 *  Limits (USB Full-Speed allows 90% of each 1 ms frame for periodic traffic):
 *  - 10 channels in total (e.g. 6 in / 4 out, 960 bytes per ms) work in every case measured.
 *  - 12 (6 in / 6 out) does not fit: Windows refuses the second stream or never polls it.
 *  - Odd channel counts (no standard speaker layout) fail in Windows shared mode.
 *
 *  Uses the same USB peripheral and ST device core as UsbHandle (CDC): use one or the other.
 *
 *  Usage:
 *  \code
 *  UsbAudio usb_audio;
 *  hw.Init();
 *  hw.SetAudioBlockSize(48);
 *  UsbAudio::Config cfg;            // 4 out / 6 in by default
 *  usb_audio.Init(cfg);             // before StartAudio: sets up PLL3 for the clock lock
 *  hw.StartAudio(AudioCallback);    // the callback calls OnAudioBlock, ReadPlayback, WriteRecord
 *  usb_audio.Start();               // connect to the host
 *  \endcode
 *  The USB interrupt and the audio callback must not preempt each other (libDaisy's default: both
 *  priority 0).
 */
class UsbAudio
{
  public:
    static constexpr uint32_t kSampleRate       = 48000;
    static constexpr uint32_t kFramesPerMs      = 48;
    static constexpr uint8_t  kMaxChannels      = 8;  /**< per direction */
    static constexpr uint8_t  kMaxTotalChannels = 12; /**< see the limits above: 10 is the safe total */

    enum class Result
    {
        OK,
        ERR,
    };

    struct Config
    {
        uint8_t     out_channels; /**< host -> device ("speakers"), 1..kMaxChannels */
        uint8_t     in_channels;  /**< device -> host ("line in"), 1..kMaxChannels */
        uint16_t    vid;          /**< default 0x0483 (ST) */
        uint16_t    pid;          /**< default 0x5730 (ST's audio example). Not libDaisy's CDC PID. */
        const char* manufacturer;
        const char* product;
        bool        lock_clock; /**< trim PLL3 to the USB SOF. Without it the endpoints drift. */
        bool        dfu_magic;  /**< reboot into the DFU bootloader on the magic playback pattern */

        Config()
        : out_channels(4),
          in_channels(6),
          vid(0x0483),
          pid(0x5730),
          manufacturer("Electro-Smith"),
          product("Daisy USB Audio"),
          lock_clock(true),
          dfu_magic(true)
        {
        }
    };

    struct ClockStatus
    {
        bool     locked;  /**< phase error small for 2 s */
        float    error;   /**< frames (audio position - USB position - reference) */
        float    ppm;     /**< current PLL3 trim relative to nominal 49.152 MHz */
        uint32_t fracn;   /**< PLL3 FRACN value */
        uint32_t relocks; /**< times the phase reference was reset */
    };

    struct Stats
    {
        uint32_t out_underruns; /**< playback dropouts while streaming (idle time is not counted) */
        uint32_t in_underruns;  /**< record dropouts while streaming */
        uint32_t in_restarts;   /**< stuck iso IN packets flushed (a few per stream start is normal) */
    };

    /** Magic pattern: every sample of playback channel 1 = kMagic1 and of channel 2 = kMagic2 for 50 ms
     *  (bit exact, so WASAPI exclusive mode) reboots into the STM32 DFU bootloader. See
     *  BootloaderRequested(). */
    static constexpr int16_t kMagic1 = 0x5A3C;
    static constexpr int16_t kMagic2 = -0x2B71;

    UsbAudio() {}
    ~UsbAudio() {}

    /** Call after the board's Init() and before StartAudio(). Sets PLL3 to 49.152 MHz in fractional
     *  mode (if cfg.lock_clock) and prepares the descriptors. Does not connect yet. */
    Result Init(const Config& cfg);

    /** Connect to the host. Call after StartAudio(). */
    void Start();

    /** Change the channel layout: disconnects, rebuilds the descriptors and reconnects (≈ 0.5 s, blocks).
     *  Main loop only, not from an interrupt. */
    Result SetLayout(uint8_t out_channels, uint8_t in_channels);

    uint8_t OutChannels() const;
    uint8_t InChannels() const;

    /** Audio callback, once per block, before ReadPlayback / WriteRecord (drives the clock lock). */
    void OnAudioBlock(size_t frames);

    /** Audio callback: host playback -> dst[0 .. OutChannels()-1] (nullptr entries are skipped).
     *  Writes silence and returns false if no data was buffered. */
    bool ReadPlayback(float* const* dst, size_t frames);

    /** Audio callback: src[0 .. InChannels()-1] -> host recording (nullptr entries = silence). */
    void WriteRecord(const float* const* src, size_t frames);

    bool OutStreaming() const; /**< host has the playback interface open */
    bool InStreaming() const;  /**< host has the record interface open */

    /** The DFU magic pattern arrived (Config::dfu_magic). Then call
     *  System::ResetToBootloader(System::BootloaderMode::STM) from the main loop. */
    bool BootloaderRequested() const;

    ClockStatus GetClockStatus() const;
    Stats       GetStats() const;
};

} // namespace daisy
#endif
