// Multichannel audio passthrough: the onboard codec (SAI1) plus an external
// 8-channel TDM ADC/DAC on SAI2, configured directly with SaiHandle::Config.
//
// Use this as a starting point for your own TDM codec. For complete board
// setups (including codec register init over I2C), see the TDM_* examples.
//
// Wiring (Daisy Seed pin -> external codec):
//   SAI2  MCLK D24, SB D25, SA D26, FS D27, SCK D28
//   Block A = transmit (to the DAC), block B = receive (from the ADC); these
//   are the SaiHandle::Config defaults, set explicitly below.
//
// Channels in the audio callback:
//   in/out[0..1]  onboard codec (SAI1)
//   in/out[2..9]  external codec, TDM slots 1..8 (SAI2)
#include "daisy_seed.h"

using namespace daisy;

DaisySeed hw;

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
    // Configure SAI2 (SAI1 is used for the onboard codec).
    // SAI2 has two blocks, A and B: one is the input, the other the output.
    SaiHandle::Config sai_2_config;
    sai_2_config.periph = SaiHandle::Config::Peripheral::SAI_2;

    // Sample rate, bit depth and channel amount are the same for block A and B.
    sai_2_config.sr             = SaiHandle::Config::SampleRate::SAI_48KHZ;
    sai_2_config.bit_depth      = SaiHandle::Config::BitDepth::SAI_24BIT;
    sai_2_config.channel_amount = SaiHandle::Config::ChannelAmount::CH_AMT_8;

    // Which block is input and output, and how they are synced.
    sai_2_config.a_sync = SaiHandle::Config::Sync::SLAVE;
    sai_2_config.b_sync = SaiHandle::Config::Sync::MASTER;
    sai_2_config.a_dir  = SaiHandle::Config::Direction::TRANSMIT;
    sai_2_config.b_dir  = SaiHandle::Config::Direction::RECEIVE;

    // Frame format per block: see the codec's datasheet. The data format may
    // differ between A and B, but the frame sync polarity must be the same
    // (both ACTIVE_HIGH or both ACTIVE_LOW).
    sai_2_config.a_protocol = SaiHandle::Config::Protocol::TDM_ACTIVE_HIGH_I2S;
    sai_2_config.b_protocol = SaiHandle::Config::Protocol::TDM_ACTIVE_HIGH_MSB;

    // Pins (same as the Daisy Seed pinout sheet).
    sai_2_config.pin_config.fs   = seed::D27;
    sai_2_config.pin_config.mclk = seed::D24;
    sai_2_config.pin_config.sck  = seed::D28;
    sai_2_config.pin_config.sa   = seed::D26;
    sai_2_config.pin_config.sb   = seed::D25;

    hw.Init();                     // initializes SAI1 (onboard codec)
    hw.InitExternal(sai_2_config); // initializes SAI2

    // Block size and sample rate apply to both SAI1 and SAI2.
    hw.SetAudioBlockSize(4); // samples per callback
    hw.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);

    hw.StartAudio(AudioCallback);

    bool led = false;
    while(1)
    {
        hw.SetLed(led = !led);
        System::Delay(500);
    }
}
