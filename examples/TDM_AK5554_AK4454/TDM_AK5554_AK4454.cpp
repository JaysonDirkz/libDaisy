// TDM audio passthrough for the AK5554 + AK4454 board, 8-slot TDM (daisy_ak5554_ak4454.h)
//
// Codecs on SAI2, 8-slot TDM (I2S, active-low frame sync), 32 bit, 48 kHz:
//   - AK5554 (4-channel ADC) -> 4 inputs, TDM slots 1..4 (slots 5..8 are silent)
//   - AK4454 (4-channel DAC) -> 4 outputs, TDM slots 1..4 (slots 5..8 are not used)
//
// Wiring (Daisy Seed pin -> board):
//   SAI2  MCLK D24, SB (DAC data) D25, SA (ADC data) D26, FS D27, SCK D28
//   I2C1  SCL D11, SDA D12 (codec registers, 100 kHz)
//   GPIO  D22 = ADC power-down (PDN), D23 = DAC power-down (PDN), both active low
//
// Channels in the audio callback:
//   in/out[0..1]  Seed onboard codec (SAI1)
//   in/out[2..5]  AK5554 ADC 1..4 -> AK4454 DAC 1..4
//   in/out[6..9]  unused TDM slots
//
// StartAudio() releases PDN and writes the codec registers *after* the SAI clocks run.
#include "daisy_ak5554_ak4454.h"

using namespace daisy;

DaisyAk5554Ak4454 hw;

void AudioCallback(AudioHandle::InputBuffer  in,
                   AudioHandle::OutputBuffer out,
                   size_t                    size)
{
    for(size_t ch = 0; ch < 10; ch++)
        for(size_t i = 0; i < size; i++)
            out[ch][i] = in[ch][i];
}

int main(void)
{
    hw.Init(); // Seed, SAI2 (TDM), the I2C bus; holds both codecs in power-down
    hw.SetAudioBlockSize(48);
    hw.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);
    hw.StartAudio(AudioCallback);

    bool led = false;
    while(1)
    {
        hw.seed.SetLed(led = !led);
        System::Delay(500);
    }
}
