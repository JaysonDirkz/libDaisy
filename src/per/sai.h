#pragma once
#ifndef DSY_SAI_H
#define DSY_SAI_H

#include "daisy_core.h"
extern "C"
{
#include "util/hal_map.h"
}

namespace daisy
{
/** 
 * Support for I2S Audio Protocol with different bit-depth, samplerate options
 * Allows for master or slave, as well as freedom of selecting direction, 
 * and other behavior for each peripheral, and block.
 * 
 * DMA Transfer commands must use buffers located within non-cached memory or use cache maintenance
 * To declare an unitialized global element in the DMA memory section:
 *    int32_t DSY_DMA_BUFFER_SECTOR my_buffer[96];
 *
 * Callback functions will be called once per half of the buffer. In the above example, 
 * the callback function would be called once for every 48 samples.
 * 
 * Use SAI Handle like this:
 * 
 *  SaiHandle::Config sai_config;
 *  sai_config.periph          = SaiHandle::Config::Peripheral::SAI_1;
 *  sai_config.sr              = SaiHandle::Config::SampleRate::SAI_48KHZ;
 *  sai_config.bit_depth       = SaiHandle::Config::BitDepth::SAI_24BIT;
 *  sai_config.a_sync          = SaiHandle::Config::Sync::MASTER;
 *  sai_config.b_sync          = SaiHandle::Config::Sync::SLAVE;
 *  sai_config.a_dir           = SaiHandle::Config::Direction::RECEIVE;
 *  sai_config.b_dir           = SaiHandle::Config::Direction::TRANSMIT;
 *  sai_config.pin_config.fs   = {DSY_GPIOE, 4};
 *  sai_config.pin_config.mclk = {DSY_GPIOE, 2};
 *  sai_config.pin_config.sck  = {DSY_GPIOE, 5};
 *  sai_config.pin_config.sa   = {DSY_GPIOE, 6};
 *  sai_config.pin_config.sb   = {DSY_GPIOE, 3};
 *  // Then Initialize
 *  SaiHandle sai;
 *  sai.Init(sai_config);
 *  // Now you can use it:
 *  sai.StartDma(. . .);
 */
class SaiHandle
{
  public:
    /** Contains settings for initialising an SAI Interface */
    struct Config
    {
        /** Specifies the internal peripheral to use (mapped to different hardware pins) */
        enum class Peripheral
        {
            SAI_1,
            SAI_2,
            // SAI_3,//not implemented
        };

        /** Rate at which samples will be streaming to/from the device. */
        enum class SampleRate
        {
            SAI_8KHZ,
            SAI_16KHZ,
            SAI_32KHZ,
            SAI_48KHZ,
            SAI_96KHZ,
            // SAI_192KHZ,
        };

        /** Bit Depth that the hardware expects to be transferred to/from the device. */
        enum class BitDepth
        {
            SAI_16BIT,
            SAI_16BIT_EXT,
            SAI_24BIT,
            SAI_32BIT,
            SIZE,
        };

        /** Specifies whether a particular block is the master or the slave 
         ** If both are set to slave, no MCLK signal will be used, and it is
         ** expected that the codec will have its own xtal.
         */
        enum class Sync
        {
            MASTER,
            SLAVE,
        };

        /** Specifies the direction for each peripheral block. */
        enum class Direction
        {
            TRANSMIT,
            RECEIVE,
        };

        /** Amount of audio channels per SAI subblock (same for input and output),
         * So CH_AMT_2 will give you 2 inputs and 2 outputs.
        */
        enum class ChannelAmount : uint32_t
        {
            CH_AMT_2 = 2,
            CH_AMT_4 = 4,
            CH_AMT_6 = 6,
            // CH_AMT_7 = 7,// not working yet (there is a divide by 2U somewhere in the stm32h7xx_hal_sai.h (may not be possible))
            // has something to do with SAI_FS_CHANNEL_IDENTIFICATION
            CH_AMT_8 = 8, // max channels for 24/32 bit audio
            // CH_AMT_10 = 10,// not working yet
            // CH_AMT_12 = 12,// not working yet
            // CH_AMT_14 = 14,// not working yet
            CH_AMT_16 = 16, // only works with 16bit audio
        };

        /** Determines the start of the frame. */
        enum class FrameSyncPolarity : uint32_t
        {
            ACTIVE_HIGH,
            ACTIVE_LOW,
        };

        /** Determines how the data is received/transmitted.
         * Essentially determines the delay in clock cycles between the first data bit and the frame sync signal.
         */
        enum class DataFormat : uint32_t
        {
            STANDARD_I2S,// data bit delayed by 1 clock pulse
            LEFT_JUSTIFIED,// data packed to the left (no delay)
            RIGHT_JUSTIFIED,// data packed to the right (delayed by (slotSize - bitDepth) clock pulses)
        };

        /** Determines:
         * - protocol type: STEREO or TDM,
         * - sync polarity: ACTIVE LOW or ACTIVE HIGH,
         * - sync offset: I2S or MSB/LSB
         */
        enum class Protocol : uint32_t
        {
            STEREO_ACTIVE_LOW_I2S,
            STEREO_ACTIVE_HIGH_MSB,// default for internal codec
            STEREO_ACTIVE_HIGH_LSB,
            TDM_ACTIVE_HIGH_MSB,
            TDM_ACTIVE_HIGH_I2S,
            TDM_ACTIVE_LOW_I2S,
        };

        Peripheral periph;
        struct
        {
            dsy_gpio_pin mclk, fs, sck, sa, sb;
        } pin_config;
        SampleRate          sr;
        BitDepth            bit_depth;
        ChannelAmount       channel_amount;
        Protocol            a_protocol, b_protocol;
        // FrameSyncPolarity   sync_polarity;
        Sync                a_sync, b_sync;
        Direction           a_dir, b_dir;
        // DataFormat          a_format, b_format;

        //constructor
        Config() :
        // defaults because of backwards compatibility with the internal codec
            channel_amount(ChannelAmount::CH_AMT_2),
            // sync_polarity(FrameSyncPolarity::ACTIVE_HIGH),
            // a_format(DataFormat::LEFT_JUSTIFIED),
            // b_format(DataFormat::LEFT_JUSTIFIED),
            a_protocol(Protocol::STEREO_ACTIVE_HIGH_MSB),
            b_protocol(Protocol::STEREO_ACTIVE_HIGH_MSB),
        // other defaults, to make configuration less verbose
            a_sync(Sync::SLAVE),
            b_sync(Sync::MASTER),
            a_dir(Direction::TRANSMIT),
            b_dir(Direction::RECEIVE)
        {
        }
    };

    /** Return values for SAI functions */
    enum class Result
    {
        OK,
        ERR,
    };

    SaiHandle() : pimpl_(nullptr) {}
    SaiHandle(const SaiHandle& other) = default;
    SaiHandle& operator=(const SaiHandle& other) = default;

    /** Initializes an SAI peripheral */
    Result Init(const Config& config);

    /** Deinitializes an SAI peripheral */
    Result DeInit();

    /** Returns the current configuration */
    const Config& GetConfig() const;

    size_t GetBuffsize() const;

    /** Callback Function to be called when DMA transfer is complete and half complete. 
     ** This callback is prepared however the data is transmitted/received from the device.
     ** For example, using an AK4556 the data will be interleaved 24bit MSB Justified
     ** 
     ** The hid/audio class will be allow for type conversions, de-interleaving, etc.
     */
    typedef void (*CallbackFunctionPtr)(int32_t* in, int32_t* out, size_t size);

    /** Starts Rx and Tx in Circular Buffer Mode 
     ** The callback will be called when half of the buffer is ready, 
     ** and will one block of samples per callback.
     */
    Result StartDma(int32_t*            buffer_rx,
                    int32_t*            buffer_tx,
                    size_t              blocksize,
                    CallbackFunctionPtr callback);

    /** Stops the DMA stream for the SAI blocks in use. */
    Result StopDma();

    /** Returns the samplerate based on the current configuration */
    float GetSampleRate();

    /** Returns the number of samples per audio block 
     ** Calculated as Buffer Size / 2 / number of channels */
    size_t GetBlockSize();

    /** Returns the Block Rate of the current stream based on the size 
     ** of the buffer passed in, and the current samplerate. 
     */
    float GetBlockRate();

    /** Returns the current offset within the SAI buffer, will be either 0 or size/2 */
    size_t GetOffset() const;

    inline bool IsInitialized() const
    {
        return pimpl_ == nullptr ? false : true;
    }

    class Impl; /**< Private Implementation class */

  private:
    Impl* pimpl_; /**< Private Implementation */
};

} // namespace daisy

#endif
