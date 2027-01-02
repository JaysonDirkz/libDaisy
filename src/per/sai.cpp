#include "per/sai.h"
#include "daisy_core.h"
#include "sys/system.h"

namespace daisy
{
class SaiHandle::Impl
{
  public:
    enum class PeripheralBlock
    {
        BLOCK_A,
        BLOCK_B,
    };

    SaiHandle::Result        Init(const SaiHandle::Config& config);
    SaiHandle::Result        DeInit();
    const SaiHandle::Config& GetConfig() const { return config_; }

    SaiHandle::Result StartDmaTransfer(int32_t*                       buffer_rx,
                                       int32_t*                       buffer_tx,
                                       size_t                         blocksize,
                                       SaiHandle::CallbackFunctionPtr callback);
    SaiHandle::Result StopDmaTransfer();

    // Utility functions
    float  GetSampleRate();
    size_t GetBlockSize();
    float  GetBlockRate();

    SaiHandle::Config config_;
    SAI_HandleTypeDef sai_a_handle_, sai_b_handle_;
    DMA_HandleTypeDef sai_a_dma_handle_, sai_b_dma_handle_;

    // Data kept for Callback usage
    int32_t *                      buff_rx_, *buff_tx_;
    size_t                         double_buff_size_;
    SaiHandle::CallbackFunctionPtr callback_;

    /** Offset stored for weird inter-SAI stuff.*/
    size_t dma_offset;

    /** Callback that dispatches user callback from Cplt and HalfCplt DMA Callbacks */
    void InternalCallback(size_t offset);

    /** Pin Initiazlization */
    void InitPins();
    void DeInitPins();

    /** DMA Initialization */
    void InitDma(PeripheralBlock block);
    void DeInitDma(PeripheralBlock block);

  private:
    // HAL_StatusTypeDef InitSaiHAL(
    //     SAI_HandleTypeDef               *hsai,
    //     SaiHandle::Config::DataFormat   dataformat,
    //     uint32_t                        datasize,
    //     uint32_t                        nbslot
    // );
    HAL_StatusTypeDef InitProtocol(
        SAI_HandleTypeDef           *hsai,
        SaiHandle::Config::Protocol protocol,
        uint32_t                    datasize,
        uint32_t                    nbslot
    );
    HAL_StatusTypeDef InitTDM(SAI_HandleTypeDef *hsai, uint32_t datasize, uint32_t nbslot);
};

// ================================================================
// Generic Error Handler
// ================================================================

static void Error_Handler()
{
    asm("bkpt 255");
    while(1) {}
}

// ================================================================
// Static References for available SaiHandle::Impls
// ================================================================

static SaiHandle::Impl sai_handles[2];

// ================================================================
// SAI Functions
// ================================================================

SaiHandle::Result SaiHandle::Impl::Init(const SaiHandle::Config& config)
{
    // do some init stuff
    const int sai_idx = int(config.periph);
    if(sai_idx >= 2)
        return Result::ERR;

    // Default Buffer states
    buff_rx_   = nullptr;
    buff_tx_   = nullptr;
    double_buff_size_ = 0;
    config_    = config;

    SAI_Block_TypeDef* a_instances[2] = {SAI1_Block_A, SAI2_Block_A};
    SAI_Block_TypeDef* b_instances[2] = {SAI1_Block_B, SAI2_Block_B};

    sai_a_handle_.Instance = a_instances[sai_idx];
    sai_b_handle_.Instance = b_instances[sai_idx];

    // Samplerate
    switch(config.sr)
    {
        case Config::SampleRate::SAI_8KHZ:
            sai_a_handle_.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_8K;
            sai_b_handle_.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_8K;
            break;
        case Config::SampleRate::SAI_16KHZ:
            sai_a_handle_.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_16K;
            sai_b_handle_.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_16K;
            break;
        case Config::SampleRate::SAI_32KHZ:
            sai_a_handle_.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_32K;
            sai_b_handle_.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_32K;
            break;
        case Config::SampleRate::SAI_48KHZ:
            sai_a_handle_.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_48K;
            sai_b_handle_.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_48K;
            break;
        case Config::SampleRate::SAI_96KHZ:
            sai_a_handle_.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_96K;
            sai_b_handle_.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_96K;
            break;
        case Config::SampleRate::SAI_192KHZ:
            sai_a_handle_.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_192K;
            sai_b_handle_.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_192K;
            break;
        default: break;
    }
    const bool both_blocks_slave = config.a_sync == Config::Sync::SLAVE
                                   && config.b_sync == Config::Sync::SLAVE;

    // Audio Mode A
    if(config.a_sync == Config::Sync::MASTER)
    {
        sai_a_handle_.Init.AudioMode
            = config.a_dir == Config::Direction::TRANSMIT ? SAI_MODEMASTER_TX
                                                          : SAI_MODEMASTER_RX;
        sai_a_handle_.Init.Synchro = SAI_ASYNCHRONOUS;
    }
    else
    {
        sai_a_handle_.Init.AudioMode
            = config.a_dir == Config::Direction::TRANSMIT ? SAI_MODESLAVE_TX
                                                          : SAI_MODESLAVE_RX;
        // In external-clock dual-slave mode, Block A follows Block B since pins
        // exposed on SOMs are mostly from the Block B.
        sai_a_handle_.Init.Synchro = SAI_SYNCHRONOUS;
    }
    // Audio Mode B
    if(config.b_sync == Config::Sync::MASTER)
    {
        sai_b_handle_.Init.AudioMode
            = config.b_dir == Config::Direction::TRANSMIT ? SAI_MODEMASTER_TX
                                                          : SAI_MODEMASTER_RX;
        sai_b_handle_.Init.Synchro = SAI_ASYNCHRONOUS;
    }
    else
    {
        sai_b_handle_.Init.AudioMode
            = config.b_dir == Config::Direction::TRANSMIT ? SAI_MODESLAVE_TX
                                                          : SAI_MODESLAVE_RX;
        // When no channel is the master, B will remain async.
        sai_b_handle_.Init.Synchro
            = both_blocks_slave ? SAI_ASYNCHRONOUS : SAI_SYNCHRONOUS;
    }

    // FrameSync
    // switch(config.sync_polarity) {
    // case Config::FrameSyncPolarity::ACTIVE_HIGH:
    //     sai_a_handle_.FrameInit.FSPolarity     = SAI_FS_ACTIVE_HIGH;
    //     sai_b_handle_.FrameInit.FSPolarity     = SAI_FS_ACTIVE_HIGH;
    // break;
    // case Config::FrameSyncPolarity::ACTIVE_LOW:
    //     sai_a_handle_.FrameInit.FSPolarity     = SAI_FS_ACTIVE_LOW;
    //     sai_b_handle_.FrameInit.FSPolarity     = SAI_FS_ACTIVE_LOW;
    // break;
    // default: break;
    // }

    // Bitdepth
    // This is currently fixed to be the same per block.
    uint8_t  bd     = SAI_PROTOCOL_DATASIZE_16BIT;
    uint32_t nbslot = (uint32_t)config.channel_amount;
    switch(config.bit_depth)
    {
        case Config::BitDepth::SAI_16BIT: bd = SAI_PROTOCOL_DATASIZE_16BIT; break;
        case Config::BitDepth::SAI_16BIT_EXT: bd = SAI_PROTOCOL_DATASIZE_16BITEXTENDED; break;
        case Config::BitDepth::SAI_24BIT: bd = SAI_PROTOCOL_DATASIZE_24BIT; break;
        case Config::BitDepth::SAI_32BIT: bd = SAI_PROTOCOL_DATASIZE_32BIT; break;
        default: break;
    }

    // MCLK is 512 * fs, except at 96 kHz: 49.152 MHz is more than codecs accept, so 256 * fs there (as at 48 kHz: 24.576 MHz).
    // 192 kHz also uses 256 * fs, as in upstream libDaisy (Seed3 only).
    const bool     fast             = config.sr == Config::SampleRate::SAI_96KHZ || config.sr == Config::SampleRate::SAI_192KHZ;
    const uint32_t mck_oversampling = fast ? SAI_MCK_OVERSAMPLING_DISABLE : SAI_MCK_OVERSAMPLING_ENABLE;

    // Generic Inits that we don't have API control over.
    // A
    sai_a_handle_.Init.OutputDrive    = SAI_OUTPUTDRIVE_DISABLE;
    sai_a_handle_.Init.NoDivider      = SAI_MASTERDIVIDER_ENABLE;
    sai_a_handle_.Init.FIFOThreshold  = SAI_FIFOTHRESHOLD_EMPTY;
    sai_a_handle_.Init.SynchroExt     = SAI_SYNCEXT_DISABLE;
    sai_a_handle_.Init.MonoStereoMode = SAI_STEREOMODE;
    sai_a_handle_.Init.CompandingMode = SAI_NOCOMPANDING;
    sai_a_handle_.Init.TriState       = SAI_OUTPUT_NOTRELEASED;
    sai_a_handle_.Init.MckOverSampling= mck_oversampling;
    // B
    sai_b_handle_.Init.OutputDrive    = SAI_OUTPUTDRIVE_DISABLE;
    sai_b_handle_.Init.NoDivider      = SAI_MASTERDIVIDER_ENABLE;
    sai_b_handle_.Init.FIFOThreshold  = SAI_FIFOTHRESHOLD_EMPTY;
    sai_b_handle_.Init.SynchroExt     = SAI_SYNCEXT_DISABLE;
    sai_b_handle_.Init.MonoStereoMode = SAI_STEREOMODE;
    sai_b_handle_.Init.CompandingMode = SAI_NOCOMPANDING;
    sai_b_handle_.Init.TriState       = SAI_OUTPUT_NOTRELEASED;
    sai_b_handle_.Init.MckOverSampling= mck_oversampling;

    if(InitProtocol(&sai_a_handle_, config.a_protocol, bd, nbslot) != HAL_OK)
    // if(InitSaiHAL(&sai_a_handle_, config.a_format, bd, nbslot) != HAL_OK)
    {
        Error_Handler();
        return Result::ERR;
    }

    if(InitProtocol(&sai_b_handle_, config.b_protocol, bd, nbslot) != HAL_OK)
    // if(InitSaiHAL(&sai_b_handle_, config.b_format, bd, nbslot) != HAL_OK)
    {
        Error_Handler();
        return Result::ERR;
    }

    return Result::OK;
}

SaiHandle::Result SaiHandle::Impl::DeInit()
{
    DeInitDma(PeripheralBlock::BLOCK_A);
    DeInitDma(PeripheralBlock::BLOCK_B);

    if(HAL_SAI_DeInit(&sai_a_handle_) != HAL_OK)
        return Result::ERR;
    if(HAL_SAI_DeInit(&sai_b_handle_) != HAL_OK)
        return Result::ERR;

    return Result::OK;
}

void SaiHandle::Impl::InitDma(PeripheralBlock block)
{
    SAI_HandleTypeDef* hsai;
    DMA_HandleTypeDef* hdma;
    uint32_t           req, dir;

    if(block == PeripheralBlock::BLOCK_A)
    {
        hsai = &sai_a_handle_;
        hdma = &sai_a_dma_handle_;
        dir  = config_.a_dir == Config::Direction::RECEIVE
                  ? DMA_PERIPH_TO_MEMORY
                  : DMA_MEMORY_TO_PERIPH;
        switch (config_.periph) {
        case Config::Peripheral::SAI_1:     req = DMA_REQUEST_SAI1_A; break;
        case Config::Peripheral::SAI_2:     req = DMA_REQUEST_SAI2_A; break;
        // case Config::Peripheral::SAI_3:     req = DMA_REQUEST_SAI3_A; break;
        default: break;
        }

        if(config_.periph == Config::Peripheral::SAI_1)
            hdma->Instance = DMA1_Stream0;
        else
            hdma->Instance = DMA1_Stream3;
    }
    else
    {
        hsai = &sai_b_handle_;
        hdma = &sai_b_dma_handle_;
        dir  = config_.b_dir == Config::Direction::RECEIVE
                  ? DMA_PERIPH_TO_MEMORY
                  : DMA_MEMORY_TO_PERIPH;
        req = config_.periph == Config::Peripheral::SAI_1 ? DMA_REQUEST_SAI1_B
                                                        : DMA_REQUEST_SAI2_B;

        if(config_.periph == Config::Peripheral::SAI_1)
            hdma->Instance = DMA1_Stream1;
        else
            hdma->Instance = DMA1_Stream4;
    }

    // Generic
    hdma->Init.Request             = req;
    hdma->Init.Direction           = dir;
    hdma->Init.PeriphInc           = DMA_PINC_DISABLE;
    hdma->Init.MemInc              = DMA_MINC_ENABLE;
    hdma->Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
    hdma->Init.MemDataAlignment    = DMA_MDATAALIGN_WORD;
    hdma->Init.Mode                = DMA_CIRCULAR;
    hdma->Init.Priority            = DMA_PRIORITY_HIGH;
    hdma->Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    if(HAL_DMA_Init(hdma) != HAL_OK)
    {
        Error_Handler();
    }
    __HAL_LINKDMA(hsai, hdmarx, *hdma);
    __HAL_LINKDMA(hsai, hdmatx, *hdma);
}

void SaiHandle::Impl::DeInitDma(PeripheralBlock block)
{
    if(block == PeripheralBlock::BLOCK_A)
    {
        HAL_DMA_DeInit(sai_a_handle_.hdmarx);
        HAL_DMA_DeInit(sai_a_handle_.hdmatx);
    }
    else if(block == PeripheralBlock::BLOCK_B)
    {
        HAL_DMA_DeInit(sai_b_handle_.hdmarx);
        HAL_DMA_DeInit(sai_b_handle_.hdmatx);
    }
}

void SaiHandle::Impl::InternalCallback(size_t offset)
{
    int32_t *in, *out;
    in  = buff_rx_ + offset;
    out = buff_tx_ + offset;
    if(callback_)
        callback_(in, out, double_buff_size_ / 2);
}

SaiHandle::Result
SaiHandle::Impl::StartDmaTransfer(int32_t*                       buffer_rx,
                                  int32_t*                       buffer_tx,
                                  size_t                         blocksize,
                                  SaiHandle::CallbackFunctionPtr callback)
{
    buff_rx_   = buffer_rx;
    buff_tx_   = buffer_tx;
    double_buff_size_ = blocksize * (size_t)config_.channel_amount * 2;
    callback_  = callback;

    const bool a_slave = config_.a_sync == Config::Sync::SLAVE;
    const bool b_slave = config_.b_sync == Config::Sync::SLAVE;

    auto start_block
        = [&](SAI_HandleTypeDef* hsai, Config::Direction dir) -> bool {
        HAL_StatusTypeDef status
            = dir == Config::Direction::RECEIVE
                  ? HAL_SAI_Receive_DMA(hsai, (uint8_t*)buffer_rx, double_buff_size_)
                  : HAL_SAI_Transmit_DMA(hsai, (uint8_t*)buffer_tx, double_buff_size_);
        return status == HAL_OK;
    };

    // Start synchronous slave before its source when there is one master/async block.
    // In dual-slave external-clock mode, start B first because A is configured synchronous to B.
    if(a_slave && b_slave)
    {
        if(!start_block(&sai_b_handle_, config_.b_dir)
           || !start_block(&sai_a_handle_, config_.a_dir))
            return Result::ERR;
    }
    else if(a_slave)
    {
        if(!start_block(&sai_a_handle_, config_.a_dir)
           || !start_block(&sai_b_handle_, config_.b_dir))
            return Result::ERR;
    }
    else
    {
        if(!start_block(&sai_b_handle_, config_.b_dir)
           || !start_block(&sai_a_handle_, config_.a_dir))
            return Result::ERR;
    }

    return Result::OK;
}
SaiHandle::Result SaiHandle::Impl::StopDmaTransfer()
{
    HAL_StatusTypeDef status_a = HAL_SAI_DMAStop(&sai_a_handle_);
    HAL_StatusTypeDef status_b = HAL_SAI_DMAStop(&sai_b_handle_);

    // Turning the SAI off leaves its clock dividers where they are: after the next start MCLK was inverted with respect to SCK (measured
    // on SAI2 at 48 kHz: rising 20 ns after the falling edge of SCK, and 39 ns after a power-up). The ADCs of the DXC Mother move their
    // data along with it, and then about one bit per second was read wrong. So reset the block, long enough for the (slower) kernel
    // clock, and write its registers again.
    if(config_.periph == Config::Peripheral::SAI_1)
        __HAL_RCC_SAI1_FORCE_RESET();
    else
        __HAL_RCC_SAI2_FORCE_RESET();
    System::DelayUs(20);
    if(config_.periph == Config::Peripheral::SAI_1)
        __HAL_RCC_SAI1_RELEASE_RESET();
    else
        __HAL_RCC_SAI2_RELEASE_RESET();
    const bool again = HAL_SAI_Init(&sai_a_handle_) == HAL_OK && HAL_SAI_Init(&sai_b_handle_) == HAL_OK;   // the reset cleared the registers

    return (status_a == HAL_OK && status_b == HAL_OK && again) ? Result::OK
                                                               : Result::ERR;
}

float SaiHandle::Impl::GetSampleRate()
{
    switch(config_.sr)
    {
        case Config::SampleRate::SAI_8KHZ: return 8000.f;
        case Config::SampleRate::SAI_16KHZ: return 16000.f;
        case Config::SampleRate::SAI_32KHZ: return 32000.f;
        case Config::SampleRate::SAI_48KHZ: return 48000.f;
        case Config::SampleRate::SAI_96KHZ: return 96000.f;
        case Config::SampleRate::SAI_192KHZ: return 192000.f;
        default: return 48000.f;
    }
}
size_t SaiHandle::Impl::GetBlockSize()
{
    // Buffer handled in halves, 2 samples per frame (1 per channel)
    return double_buff_size_ / (size_t)config_.channel_amount / 2;
}
float SaiHandle::Impl::GetBlockRate()
{
    return GetSampleRate() / GetBlockSize();
}

void SaiHandle::Impl::InitPins()
{
    bool             is_master;
    GPIO_InitTypeDef GPIO_InitStruct;
    GPIO_TypeDef*    port;
    Pin              cfg[] = {config_.pin_config.fs,
                 config_.pin_config.mclk,
                 config_.pin_config.sck,
                 config_.pin_config.sa,
                 config_.pin_config.sb};
    // Special Case checks
    Pin sck_af_pin = Pin(PORTA, 2);
    is_master      = (config_.a_sync == Config::Sync::MASTER
                 || config_.b_sync == Config::Sync::MASTER);
    // Generics
    GPIO_InitStruct.Mode  = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull  = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_MEDIUM;
    for(size_t i = 0; i < 5; i++)
    {
        // Skip MCLK if not master.
        if(config_.pin_config.mclk == cfg[i] && !is_master)
            continue;

        // Special case for SAI2-sck (should add a map for Alternate Functions at some point..)
        switch(config_.periph)
        {
            case Config::Peripheral::SAI_1:
                GPIO_InitStruct.Alternate = GPIO_AF6_SAI1;
                break;
            case Config::Peripheral::SAI_2:
                GPIO_InitStruct.Alternate
                    = cfg[i] == sck_af_pin ? GPIO_AF8_SAI2 : GPIO_AF10_SAI2;
                break;
            default: break;
        }

        GPIO_InitStruct.Pin = GetHALPin(cfg[i]);
        port                = GetHALPort(cfg[i]);
        HAL_GPIO_Init(port, &GPIO_InitStruct);
    }
}

void SaiHandle::Impl::DeInitPins()
{
    GPIO_TypeDef* port;
    uint16_t      pin;
    bool          is_master;
    is_master = (config_.a_sync == Config::Sync::MASTER
                 || config_.b_sync == Config::Sync::MASTER);
    if(is_master)
    {
        port = GetHALPort(config_.pin_config.mclk);
        pin  = GetHALPin(config_.pin_config.mclk);
        HAL_GPIO_DeInit(port, pin);
    }
    port = GetHALPort(config_.pin_config.fs);
    pin  = GetHALPin(config_.pin_config.fs);
    HAL_GPIO_DeInit(port, pin);
    port = GetHALPort(config_.pin_config.sck);
    pin  = GetHALPin(config_.pin_config.sck);
    HAL_GPIO_DeInit(port, pin);
    port = GetHALPort(config_.pin_config.sa);
    pin  = GetHALPin(config_.pin_config.sa);
    HAL_GPIO_DeInit(port, pin);
    port = GetHALPort(config_.pin_config.sb);
    pin  = GetHALPin(config_.pin_config.sb);
    HAL_GPIO_DeInit(port, pin);
}

// ================================================================
// Custom implementations of HAL_SAI_InitProtocol and HAL_SAI_InitPcm function from stm32h7xx_hal_sai.c
// Needed to custom define frame sync polarity and offset for TDM protocol.
// ================================================================

// HAL_StatusTypeDef SaiHandle::Impl::InitSaiHAL(SAI_HandleTypeDef *hsai, SaiHandle::Config::DataFormat dataformat, uint32_t datasize, uint32_t nbslot)
// {
//     HAL_StatusTypeDef status;

//     /* Check the parameters */
//     assert_param(IS_SAI_PROTOCOL_DATASIZE(datasize));

//     if (nbslot <= 2) {
//         switch (dataformat) {
//         case SaiHandle::Config::DataFormat::STANDARD_I2S :
//             status = HAL_SAI_InitProtocol(hsai, SAI_I2S_STANDARD, datasize, nbslot);
//         break;
//         case SaiHandle::Config::DataFormat::LEFT_JUSTIFIED :
//             status = HAL_SAI_InitProtocol(hsai, SAI_I2S_MSBJUSTIFIED, datasize, nbslot);
//         break;
//         case SaiHandle::Config::DataFormat::RIGHT_JUSTIFIED :
//             status = HAL_SAI_InitProtocol(hsai, SAI_I2S_LSBJUSTIFIED, datasize, nbslot);
//         break;
//         default :
//             status = HAL_ERROR;
//         }
//     } else { // higher than 2
//         status = InitTDM(hsai, datasize, nbslot);
//     }

//     // Define offset.
//     switch (dataformat) {
//     case SaiHandle::Config::DataFormat::STANDARD_I2S :
//         hsai->FrameInit.FSOffset       = SAI_FS_BEFOREFIRSTBIT;
//     break;
//     case SaiHandle::Config::DataFormat::LEFT_JUSTIFIED :
//     case SaiHandle::Config::DataFormat::RIGHT_JUSTIFIED :
//         hsai->FrameInit.FSOffset       = SAI_FS_FIRSTBIT;
//     break;
//     default :
//         status = HAL_ERROR;
//     break;
//     }

//     if (status == HAL_OK)
//     {
//         status = HAL_SAI_Init(hsai);
//     }

//     return status;
// }

HAL_StatusTypeDef SaiHandle::Impl::InitProtocol(SAI_HandleTypeDef *hsai, SaiHandle::Config::Protocol protocol, uint32_t datasize, uint32_t nbslot)
{
    HAL_StatusTypeDef status;

    /* Check the parameters */
    assert_param(IS_SAI_PROTOCOL_DATASIZE(datasize));

    switch (protocol)
    {
    case SaiHandle::Config::Protocol::STEREO_ACTIVE_LOW_I2S :
        status = HAL_SAI_InitProtocol(hsai, SAI_I2S_STANDARD, datasize, nbslot);
    break;
    case SaiHandle::Config::Protocol::STEREO_ACTIVE_HIGH_MSB :
        status = HAL_SAI_InitProtocol(hsai, SAI_I2S_MSBJUSTIFIED, datasize, nbslot);
    break;
    case SaiHandle::Config::Protocol::STEREO_ACTIVE_HIGH_LSB :
        status = HAL_SAI_InitProtocol(hsai, SAI_I2S_LSBJUSTIFIED, datasize, nbslot);
    break;
    // If TDM first define frame sync polarity and offset.
    case SaiHandle::Config::Protocol::TDM_ACTIVE_HIGH_MSB :
        hsai->FrameInit.FSPolarity     = SAI_FS_ACTIVE_HIGH;
        hsai->FrameInit.FSOffset       = SAI_FS_FIRSTBIT;
        status = InitTDM(hsai, datasize, nbslot);
    break;
    case SaiHandle::Config::Protocol::TDM_ACTIVE_HIGH_I2S :
        hsai->FrameInit.FSPolarity     = SAI_FS_ACTIVE_HIGH;
        hsai->FrameInit.FSOffset       = SAI_FS_BEFOREFIRSTBIT;
        status = InitTDM(hsai, datasize, nbslot);
    break;
    case SaiHandle::Config::Protocol::TDM_ACTIVE_LOW_I2S :
        hsai->FrameInit.FSPolarity     = SAI_FS_ACTIVE_LOW;
        hsai->FrameInit.FSOffset       = SAI_FS_BEFOREFIRSTBIT;
        status = InitTDM(hsai, datasize, nbslot);
    break;
    default :
        status = HAL_ERROR;
    break;
    }

    if (status == HAL_OK)
    {
        status = HAL_SAI_Init(hsai);
    }

    return status;
}

HAL_StatusTypeDef SaiHandle::Impl::InitTDM(SAI_HandleTypeDef *hsai, uint32_t datasize, uint32_t nbslot)
{
    HAL_StatusTypeDef status = HAL_OK;

    hsai->Init.Protocol            = SAI_FREE_PROTOCOL;
    hsai->Init.FirstBit            = SAI_FIRSTBIT_MSB;
    /* Compute ClockStrobing according AudioMode */
    if ((hsai->Init.AudioMode == SAI_MODEMASTER_TX) || (hsai->Init.AudioMode == SAI_MODESLAVE_TX))
    {
        /* Transmit */
        // hsai->Init.ClockStrobing     = SAI_CLOCKSTROBING_RISINGEDGE;
        hsai->Init.ClockStrobing     = SAI_CLOCKSTROBING_FALLINGEDGE;
    }
    else
    {
        /* Receive */
        hsai->Init.ClockStrobing     = SAI_CLOCKSTROBING_FALLINGEDGE;
        // hsai->Init.ClockStrobing     = SAI_CLOCKSTROBING_RISINGEDGE;
    }
    hsai->FrameInit.FSDefinition   = SAI_FS_STARTFRAME;
    // hsai->FrameInit.FSDefinition   = SAI_FS_CHANNEL_IDENTIFICATION;
    //   hsai->FrameInit.FSPolarity     = SAI_FS_ACTIVE_HIGH; // already defined outside
    // hsai->FrameInit.FSOffset       = SAI_FS_BEFOREFIRSTBIT; // already defined outside
    // hsai->FrameInit.ActiveFrameLength = 13;
    hsai->SlotInit.FirstBitOffset  = 0;
    hsai->SlotInit.SlotNumber      = nbslot;
    hsai->SlotInit.SlotActive      = SAI_SLOTACTIVE_ALL;

    switch (datasize)
    {
        case SAI_PROTOCOL_DATASIZE_16BIT:
        hsai->Init.DataSize = SAI_DATASIZE_16;
        hsai->FrameInit.FrameLength = 16U * nbslot;
        hsai->SlotInit.SlotSize = SAI_SLOTSIZE_16B;
        break;
        case SAI_PROTOCOL_DATASIZE_16BITEXTENDED :
        hsai->Init.DataSize = SAI_DATASIZE_16;
        hsai->FrameInit.FrameLength = 32U * nbslot;
        hsai->SlotInit.SlotSize = SAI_SLOTSIZE_32B;
        break;
        case SAI_PROTOCOL_DATASIZE_24BIT :
        hsai->Init.DataSize = SAI_DATASIZE_24;
        hsai->FrameInit.FrameLength = 32U * nbslot;
        hsai->SlotInit.SlotSize = SAI_SLOTSIZE_32B;
        break;
        case SAI_PROTOCOL_DATASIZE_32BIT:
        hsai->Init.DataSize = SAI_DATASIZE_32;
        hsai->FrameInit.FrameLength = 32U * nbslot;
        hsai->SlotInit.SlotSize = SAI_SLOTSIZE_32B;
        break;
        default :
        status = HAL_ERROR;
        break;
    }

    hsai->FrameInit.ActiveFrameLength = hsai->FrameInit.FrameLength / 2;

    return status;
}

// ================================================================
// HAL Service Functions
// ================================================================

extern "C" void HAL_SAI_MspInit(SAI_HandleTypeDef* hsai)
{
    // Due to the BlockA/BlockB stuff right now
    // it is required that they both be used.
    // We could add a layer of separate config for them.
    if(hsai->Instance == SAI1_Block_A || hsai->Instance == SAI1_Block_B)
    {
        // Since this isn't using the daisy gpio yet, we need to manually start the necessary pclks
        // these aren't all used on all hardware, but they cover existing hardware so far.
        __HAL_RCC_GPIOA_CLK_ENABLE();
        __HAL_RCC_GPIOE_CLK_ENABLE();
        __HAL_RCC_GPIOG_CLK_ENABLE();
        __HAL_RCC_SAI1_CLK_ENABLE();
        sai_handles[0].InitPins();
        __HAL_RCC_DMA1_CLK_ENABLE();
        sai_handles[0].InitDma(hsai->Instance == SAI1_Block_A
                                   ? SaiHandle::Impl::PeripheralBlock::BLOCK_A
                                   : SaiHandle::Impl::PeripheralBlock::BLOCK_B);
    }
    else if(hsai->Instance == SAI2_Block_A || hsai->Instance == SAI2_Block_B)
    {
        __HAL_RCC_GPIOA_CLK_ENABLE();
        __HAL_RCC_GPIOD_CLK_ENABLE();
        __HAL_RCC_GPIOG_CLK_ENABLE();
        __HAL_RCC_SAI2_CLK_ENABLE();
        sai_handles[1].InitPins();
        __HAL_RCC_DMA1_CLK_ENABLE();
        sai_handles[1].InitDma(hsai->Instance == SAI2_Block_A
                                   ? SaiHandle::Impl::PeripheralBlock::BLOCK_A
                                   : SaiHandle::Impl::PeripheralBlock::BLOCK_B);
    }
}
extern "C" void HAL_SAI_MspDeInit(SAI_HandleTypeDef* hsai)
{
    if(hsai->Instance == SAI1_Block_A)
    {
        __HAL_RCC_SAI1_CLK_DISABLE();
        sai_handles[0].DeInitPins();
    }
    else if(hsai->Instance == SAI2_Block_A)
    {
        __HAL_RCC_SAI2_CLK_DISABLE();
        sai_handles[1].DeInitPins();
    }
}

// ================================================================
// ISRs and event handlers
// ================================================================

extern "C" void DMA1_Stream0_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&sai_handles[0].sai_a_dma_handle_);
}

extern "C" void DMA1_Stream1_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&sai_handles[0].sai_b_dma_handle_);
}

extern "C" void DMA1_Stream3_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&sai_handles[1].sai_a_dma_handle_);
}

extern "C" void DMA1_Stream4_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&sai_handles[1].sai_b_dma_handle_);
}

extern "C" void HAL_SAI_RxHalfCpltCallback(SAI_HandleTypeDef* hsai)
{
    if(hsai->Instance == SAI1_Block_A || hsai->Instance == SAI1_Block_B)
    {
        sai_handles[0].dma_offset = 0;
        sai_handles[0].InternalCallback(0);
    }
    else if(hsai->Instance == SAI2_Block_A || hsai->Instance == SAI2_Block_B)
    {
        sai_handles[1].dma_offset = 0;
        sai_handles[1].InternalCallback(0);
    }
}

extern "C" void HAL_SAI_RxCpltCallback(SAI_HandleTypeDef* hsai)
{
    if(hsai->Instance == SAI1_Block_A || hsai->Instance == SAI1_Block_B)
    {
        sai_handles[0].dma_offset = sai_handles[0].double_buff_size_ / 2;
        sai_handles[0].InternalCallback(sai_handles[0].dma_offset);
    }
    else if(hsai->Instance == SAI2_Block_A || hsai->Instance == SAI2_Block_B)
    {
        sai_handles[1].dma_offset = sai_handles[1].double_buff_size_ / 2;
        sai_handles[1].InternalCallback(sai_handles[1].dma_offset);
    }
}

// ================================================================
// SaiHandle -> SaiHandle::Pimpl
// ================================================================

SaiHandle::Result SaiHandle::Init(const Config& config)
{
    pimpl_ = &sai_handles[int(config.periph)];
    return pimpl_->Init(config);
}
SaiHandle::Result SaiHandle::DeInit()
{
    if(!IsInitialized())
        return Result::ERR;
    return pimpl_->DeInit();
}
const SaiHandle::Config& SaiHandle::GetConfig() const
{
    return pimpl_->GetConfig();
}

SaiHandle::Result SaiHandle::StartDma(int32_t*            buffer_rx,
                                      int32_t*            buffer_tx,
                                      size_t              blocksize,
                                      CallbackFunctionPtr callback)
{
    return pimpl_->StartDmaTransfer(buffer_rx, buffer_tx, blocksize, callback);
}

SaiHandle::Result SaiHandle::StopDma()
{
    return pimpl_->StopDmaTransfer();
}

float SaiHandle::GetSampleRate()
{
    return pimpl_->GetSampleRate();
}

size_t SaiHandle::GetBlockSize()
{
    return pimpl_->GetBlockSize();
}

float SaiHandle::GetBlockRate()
{
    return pimpl_->GetBlockRate();
}

size_t SaiHandle::GetOffset() const
{
    return pimpl_->dma_offset;
}

size_t SaiHandle::GetBuffsize() const
{
    return pimpl_->double_buff_size_;
}


} // namespace daisy
