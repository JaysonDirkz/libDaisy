// TDM audio passthrough for the AK5554 + AK4438 board (daisy_ak5554_ak4438.h)
//
// Codecs on SAI2, 8-slot TDM (MSB-justified, active-high frame sync), 32 bit, 48 kHz:
//   - AK5554 (4-channel ADC) -> 4 inputs, TDM slots 1..4 (slots 5..8 are silent)
//   - AK4438 (8-channel DAC) -> 8 outputs
//
// Wiring (Daisy Seed pin -> board):
//   SAI2  MCLK D24, SB (DAC data) D25, SA (ADC data) D26, FS D27, SCK D28
//   I2C1  SCL D11, SDA D12 (codec registers, 400 kHz)
//
// Channels in the audio callback:
//   in/out[0..1]  Seed onboard codec (SAI1)
//   in[2..5]      AK5554 ADC 1..4
//   out[2..9]     AK4438 DAC 1..8
//
// Passthrough: ADC 1..4 -> DAC 1..4, and mirrored on DAC 5..8 so every output can be tested.
#include "daisy_ak5554_ak4438.h"

using namespace daisy;

DaisyAk5554Ak4438 hw;

void AudioCallback(AudioHandle::InputBuffer  in,
                   AudioHandle::OutputBuffer out,
                   size_t                    size)
{
    for(size_t i = 0; i < size; i++)
    {
        out[0][i] = in[0][i];
        out[1][i] = in[1][i];
        for(size_t ch = 0; ch < 4; ch++)
        {
            out[2 + ch][i] = in[2 + ch][i]; // DAC 1..4
            out[6 + ch][i] = in[2 + ch][i]; // DAC 5..8
        }
    }
}

int main(void)
{
    hw.Init(); // Seed, SAI2 (TDM) and the I2C bus
    hw.SetAudioBlockSize(48);
    hw.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);
    hw.StartAudio(AudioCallback); // starts audio, then writes the codec registers and releases reset

    bool led = false;
    while(1)
    {
        hw.seed.SetLed(led = !led);
        System::Delay(500);
    }
}
