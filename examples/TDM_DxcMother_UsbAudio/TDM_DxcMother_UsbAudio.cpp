// Multichannel USB sound card on the DXC Mother board (daisy_dxc_mother.h)
//
// USB Audio Class 1.0, 48 kHz, 16 bit, on the Seed's own micro-USB port. No
// driver needed on Windows, macOS and Linux. See hid/usb_audio.h.
//
//   USB playback 1..4 -> DXC Mother outputs 1..4
//   DXC Mother inputs 1..6 -> USB recording 1..6
//   Seed codec: straight through, not on USB
//
// Other channel counts: USB_OUT and USB_IN below. USB Full-Speed has room for
// 10 channels in total (for example 4 + 6 or 8 + 2). Use even numbers: Windows
// refuses odd ones.
//
// The audio clock follows the USB clock of the computer, so nothing drifts and
// nothing is resampled. This port can't be a serial port (CDC) as well.
//
// LED: fast blink = no codec answers, slow blink = codecs connected,
//      on with a short dip = the computer is playing or recording
#include "daisy_dxc_mother.h"
#include "hid/usb_audio.h"

using namespace daisy;

static constexpr uint8_t USB_OUT = 4; // computer -> DXC Mother outputs
static constexpr uint8_t USB_IN  = 6; // DXC Mother inputs -> computer

static_assert(USB_OUT <= DaisyDxcMother::DXC_CHANNELS
                  && USB_IN <= DaisyDxcMother::DXC_CHANNELS,
              "the DXC Mother has 8 inputs and 8 outputs");
static_assert(USB_OUT + USB_IN <= 10, "more does not fit on USB Full-Speed");

DaisyDxcMother hw;
UsbAudio       usb_audio;

void AudioCallback(AudioHandle::InputBuffer  in,
                   AudioHandle::OutputBuffer out,
                   size_t                    size)
{
    usb_audio.OnAudioBlock(size); // first: keeps the audio clock locked to USB

    // Seed codec: straight through
    for(size_t ch = 0; ch < hw.SEED_CHANNELS; ch++)
        for(size_t i = 0; i < size; i++)
            out[ch][i] = in[ch][i];

    // The outputs without a USB channel: silence.
    // Every output must be written: the buffers are not cleared beforehand.
    for(size_t ch = hw.SEED_CHANNELS + USB_OUT; ch < hw.CHANNELS; ch++)
        for(size_t i = 0; i < size; i++)
            out[ch][i] = 0.f;

    // USB channel n <-> DXC Mother channel n
    usb_audio.ReadPlayback(out + hw.SEED_CHANNELS, size); // silence when idle
    usb_audio.WriteRecord(in + hw.SEED_CHANNELS, size);
}

int main(void)
{
    hw.Init();                // Seed, SAI2 (TDM) and the I2C bus: 48 kHz
    hw.SetAudioBlockSize(48); // 1 ms, the same as a USB frame

    UsbAudio::Config config;
    config.out_channels = USB_OUT;
    config.in_channels  = USB_IN;
    config.product      = "DXC Mother USB Audio";
    usb_audio.Init(config); // before StartAudio(): sets the audio PLL

    hw.StartAudio(AudioCallback); // starts audio, then writes the codec registers
    usb_audio.Start();            // connect to the computer

    while(1)
    {
        const uint32_t now = System::GetNow();

        // Follow the supply of the codec boards
        hw.PollCodecs(now);

        const bool streaming
            = usb_audio.OutStreaming() || usb_audio.InStreaming();
        if(!hw.codecs_on)
            hw.seed.SetLed(now % 200 < 100);
        else if(streaming)
            hw.seed.SetLed(now % 1000 >= 50);
        else
            hw.seed.SetLed(now % 1000 < 500);

        // Lets the computer restart the Seed in DFU mode without buttons
        // (see UsbAudio::kMagic1)
        if(usb_audio.BootloaderRequested())
            System::ResetToBootloader(System::BootloaderMode::STM);
    }
}
