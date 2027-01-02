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
// PollCodecs() in the main loop connects and configures the codecs once they have power, and follows their supply.
#include "daisy_dxc_mother.h"

using namespace daisy;

DaisyDxcMother hw;

void AudioCallback(AudioHandle::InputBuffer  in,
                   AudioHandle::OutputBuffer out,
                   size_t                    size)
{
    // Seed codec: straight through
    for(size_t ch = 0; ch < 2; ch++)
        for(size_t i = 0; i < size; i++)
            out[ch][i] = in[ch][i];

    // DXC Mother: make up the AK4438 output stage level (see
    // CodecDxcMother::DAC_MAKEUP_GAIN) so all 10 channels have the same scale
    for(size_t ch = 2; ch < 10; ch++)
        for(size_t i = 0; i < size; i++)
            out[ch][i] = in[ch][i] * CodecDxcMother::DAC_MAKEUP_GAIN;
}

int main(void)
{
    hw.Init(); // Seed, SAI2 (TDM) and the I2C bus
    hw.SetAudioBlockSize(48);
    hw.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);
    hw.StartAudio(AudioCallback); // starts audio; PollCodecs() connects the codecs

    while(1)
    {
        const uint32_t now = System::GetNow();
        hw.PollCodecs(now);
        hw.seed.SetLed(now / 500 % 2);
    }
}
