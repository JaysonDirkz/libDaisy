// TDM audio passthrough for the DXC Mother board (daisy_dxc_mother.h)
//
// Codecs on SAI2, 8-slot TDM, 32 bit, 48 kHz:
//   - 2x ADAU1979 (4-channel ADC each) -> 8 inputs
//   - 1x AK4438   (8-channel DAC)     -> 8 outputs
//
// Wiring (Daisy Seed pin -> board):
//   SAI2  MCLK D24, SB (DAC data) D25, SA (ADC data) D26, FS D27, SCK D28
//   I2C1  SCL D11, SDA D12 (codec registers, 400 kHz)
//
// Channels in the audio callback:
//   in/out[0..1]  Seed onboard codec (SAI1)
//   in/out[2..9]  DXC Mother: ADC 1..8 -> DAC 1..8
//
// StartAudio() configures the codecs over I2C *after* the SAI clocks run:
// the ADAU1979 PLL locks to the SAI clocks.
//
// The codec boards may be powered up or down at any time: PollCodecs() in the
// main loop follows their supply. The LED blinks slowly while the codecs are
// connected, fast while none of them answers.
#include "daisy_dxc_mother.h"

using namespace daisy;

DaisyDxcMother hw;

void AudioCallback(AudioHandle::InputBuffer  in,
                   AudioHandle::OutputBuffer out,
                   size_t                    size)
{
    // Seed codec and DXC Mother: straight through.
    // Every output must be written: the buffers are not cleared beforehand.
    for(size_t ch = 0; ch < hw.CHANNELS; ch++)
        for(size_t i = 0; i < size; i++)
            out[ch][i] = in[ch][i];
}

int main(void)
{
    hw.Init(); // Seed, SAI2 (TDM) and the I2C bus
    hw.SetAudioBlockSize(48);
    hw.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);
    hw.StartAudio(AudioCallback); // starts audio, then writes the codec registers

    bool     led      = false;
    uint32_t led_time = System::GetNow();
    while(1)
    {
        const uint32_t now = System::GetNow();

        // Follow the supply of the codec boards: connects and configures the
        // codecs when it comes up, releases the SAI2 pins when it is gone
        hw.PollCodecs(now);

        // LED: slow blink = codecs connected, fast blink = no codec answers
        if(now - led_time >= (hw.codecs_on ? 500u : 100u))
        {
            led_time = now;
            hw.seed.SetLed(led = !led);
        }
    }
}
