#include "daisy_seed.h"
#include "daisysp.h"

using namespace daisy;
using namespace daisysp;

DaisySeed hw;

void AudioCallback(AudioHandle::InputBuffer in, AudioHandle::OutputBuffer out, size_t size)
{
	for (size_t i = 0; i < size; i++)
	{
        /** IO from the internal codec (SAI 1) */
		out[0][i] = in[0][i];
		out[1][i] = in[1][i];

        /** IO from SAI 2 */
        out[2][i] = in[2][i];
		out[3][i] = in[3][i];
        out[4][i] = in[4][i];
		out[5][i] = in[5][i];
        out[6][i] = in[6][i];
		out[7][i] = in[7][i];
		out[8][i] = in[8][i];
		out[9][i] = in[9][i];
	}
}

int main(void)
{
    /**
     * Configure SAI 2. (SAI 1 is used for the internal audio codec.)
     * SAI 2 exists of block A and B. One of these blocks is used as input, and the other one as output.
     *  */
    SaiHandle::Config sai_2_config;

    /**Define which SAI peripherial to use. For now, this will be always SAI 2. */
    sai_2_config.periph          = SaiHandle::Config::Peripheral::SAI_2;

    /**Bit depth, the same for block A and B */
    sai_2_config.bit_depth       = SaiHandle::Config::BitDepth::SAI_24BIT;

    /** Amount of channels. This will be the same for block A and B */
    sai_2_config.channel_amount  = SaiHandle::Config::ChannelAmount::CH_AMT_8;

    /** Determines how the blocks are synced to eachother */
    // sai_2_config.a_sync          = SaiHandle::Config::Sync::SLAVE;
    // sai_2_config.b_sync          = SaiHandle::Config::Sync::MASTER;

    /** Determines which block is input and output. */
    // sai_2_config.a_dir           = SaiHandle::Config::Direction::TRANSMIT;
    // sai_2_config.b_dir           = SaiHandle::Config::Direction::RECEIVE;

    /** Frame sync polarity, same for both block A and B. Read the datasheet of codec/adc/dac to determine this setting*/
    sai_2_config.sync_polarity  = SaiHandle::Config::FrameSyncPolarity::ACTIVE_HIGH;

    /** Data format can be different for both blocks. Read the datasheet of codec/adc/dac to determine this setting*/
    sai_2_config.a_format      = SaiHandle::Config::DataFormat::STANDARD_I2S;
    sai_2_config.b_format      = SaiHandle::Config::DataFormat::LEFT_JUSTIFIED;

    /** Define pins. For now only seems to work with this setting (same as Daisy Pinout sheet) */
    sai_2_config.pin_config.fs   = seed::D27;
    sai_2_config.pin_config.mclk = seed::D24;
    sai_2_config.pin_config.sck  = seed::D28;
    sai_2_config.pin_config.sa   = seed::D26;
    sai_2_config.pin_config.sb   = seed::D25;

	hw.Init(); // SAI 1 is initialized in here.
    hw.InitExternal(sai_2_config); // Initialize SAI 2.

    // This redefines the blocksize for both SAI 1 (internal codec) and SAI 2 (external codec).
	hw.SetAudioBlockSize(4); // number of samples handled per callback

    // This redefines the samplerate for both SAI 1 (internal codec) and SAI 2 (external codec).
	hw.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);

	hw.StartAudio(AudioCallback);

	while(1) {
        hw.SetLed(1);
        System::Delay(500);
        hw.SetLed(0);
        System::Delay(500);
    }
}
