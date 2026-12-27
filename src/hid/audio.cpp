#include "hid/audio.h"
#include <string.h>

namespace daisy
{
// ================================================================
// Static Globals
// ================================================================

// Ordinarily the user would be required to provide their own buffer, but
// in the interest in encourage newcomers, and this also being an audio-centric platform
// these buffers will always be present, and usable.
//
// Words per double buffer. The second SAI can carry 8 channels (TDM): 2048 words is a block of 128.
static const size_t kAudioDoubleBufferSize[2] = {1024, 2048};
static const size_t kAudioMaxBufferSize       = 2048 / 2;
static const size_t saiPeripheralAmount       = 2;

// Static Global Buffers
// 8kB in SRAM1, non-cached memory
// 1k samples in, 1k samples out, 4 bytes per sample.
// One buffer per sai peripheral (Interleaved on hardware)
static int32_t DMA_BUFFER_MEM_SECTION dsy_audio_rx_buffer_1[1024];
static int32_t DMA_BUFFER_MEM_SECTION dsy_audio_tx_buffer_1[1024];
static int32_t DMA_BUFFER_MEM_SECTION dsy_audio_rx_buffer_2[2048];
static int32_t DMA_BUFFER_MEM_SECTION dsy_audio_tx_buffer_2[2048];

// ================================================================
// Private Implementation Definition
// ================================================================
class AudioHandle::Impl
{
  public:
    // Interface
    AudioHandle::Result Init(const AudioHandle::Config config, SaiHandle sai);
    AudioHandle::Result
                        Init(const AudioHandle::Config config, SaiHandle sai1, SaiHandle sai2);
    AudioHandle::Result DeInit();
    AudioHandle::Result Start(AudioHandle::AudioCallback callback);
    AudioHandle::Result Start(AudioHandle::InterleavingAudioCallback callback);
    AudioHandle::Result Stop();
    void                EnableExternal(bool on);
    AudioHandle::Result ChangeCallback(AudioHandle::AudioCallback callback);
    AudioHandle::Result
    ChangeCallback(AudioHandle::InterleavingAudioCallback callback);

    inline size_t GetChannels() const
    {
        return
            (sai1_.IsInitialized() ? (size_t)sai1_.GetConfig().channel_amount : 0)
          + (sai2_.IsInitialized() ? (size_t)sai2_.GetConfig().channel_amount : 0);
    }

    AudioHandle::Result SetBlockSize(size_t size)
    {
        size_t maxSize_sai_1    = kAudioDoubleBufferSize[0] / 2 / (size_t)sai1_.GetConfig().channel_amount;
        size_t maxSize_sai_2    = kAudioDoubleBufferSize[1] / 2 / (sai2_.IsInitialized() ? (size_t)sai2_.GetConfig().channel_amount : 1);
        size_t maxSize          = maxSize_sai_1 < maxSize_sai_2 ? maxSize_sai_1 : maxSize_sai_2; // get lowest
        config_.blocksize       = size <= maxSize ? size : maxSize;
        return size <= maxSize ? AudioHandle::Result::OK
                               : AudioHandle::Result::ERR;
    }

    float GetSampleRate() { return sai1_.GetSampleRate(); }

    AudioHandle::Result SetPostGain(float val)
    {
        if(val <= 0.f)
            return AudioHandle::Result::ERR;
        config_.postgain = val;
        // Precompute input adjust
        postgain_recip_ = 1.f / config_.postgain;
        // Precompute output adjust
        output_adjust_ = config_.postgain * config_.output_compensation;
        return AudioHandle::Result::OK;
    }

    AudioHandle::Result SetOutputCompensation(float val)
    {
        config_.output_compensation = val;
        // recompute output adjustment (no need to recompute input adjust here)
        output_adjust_ = config_.output_compensation * config_.postgain;
        return AudioHandle::Result::OK;
    }

    AudioHandle::Result SetSampleRate(SaiHandle::Config::SampleRate sampelrate);

    // Internal Callback
    static void InternalCallback(int32_t* in, int32_t* out, size_t framebuffer_size);
    static void InternalCallbackDeinterleaving(int32_t* in, int32_t* out, size_t framebuffer_size);

    void *callback_, *interleaved_callback_;

    // Data
    AudioHandle::Config config_;
    SaiHandle           sai1_, sai2_;
    int32_t*            buff_rx_[saiPeripheralAmount];
    int32_t*            buff_tx_[saiPeripheralAmount];
    float               postgain_recip_;
    bool                sai2_enabled_ = true;
    float               output_adjust_;
    float               output_float2int_[saiPeripheralAmount];
    int32_t             input_leftshift_[saiPeripheralAmount];

  private:
    float GetScalingFloat2Int(SaiHandle::Config::BitDepth bd);
    int32_t GetLeftshiftInput(SaiHandle::Config::BitDepth bd);
};

// ================================================================
// Static Reference for Object
// ================================================================

static AudioHandle::Impl audio_handle;

// ================================================================
// Private Implementation
// ================================================================

AudioHandle::Result AudioHandle::Impl::Init(const AudioHandle::Config config,
                                            SaiHandle                 sai)
{
    config_ = config;

    /** Precompute input left shift */
    input_leftshift_[0] = GetLeftshiftInput(sai.GetConfig().bit_depth);

    /** Precompute input level adjustment */
    if(config_.postgain > 0.f)
        postgain_recip_ = 1.f / config_.postgain;
    else
        return Result::ERR;

    /** Precompute output level adjustment */
    output_adjust_ = config_.postgain * config_.output_compensation;

    /** Precompute output float to int scaling */
    output_float2int_[0] = GetScalingFloat2Int(sai.GetConfig().bit_depth);

    if(sai.IsInitialized())
    {
        sai1_              = sai;
        config_.samplerate = sai1_.GetConfig().sr;
    }
    else
    {
        return Result::ERR;
    }
    buff_rx_[0] = dsy_audio_rx_buffer_1;
    buff_tx_[0] = dsy_audio_tx_buffer_1;
    return Result::OK;
}

AudioHandle::Result AudioHandle::Impl::Init(const AudioHandle::Config config,
                                            SaiHandle                 sai1,
                                            SaiHandle                 sai2)
{
    this->Init(config, sai1);
    input_leftshift_[1] = GetLeftshiftInput(sai2.GetConfig().bit_depth);
    output_float2int_[1] = GetScalingFloat2Int(sai2.GetConfig().bit_depth);
    sai2_       = sai2;
    buff_rx_[1] = dsy_audio_rx_buffer_2;
    buff_tx_[1] = dsy_audio_tx_buffer_2;
    // How do we want to handle the rx/tx buffs for the second peripheral of audio..?
    return Result::OK;
}

AudioHandle::Result AudioHandle::Impl::DeInit()
{
    Stop();
    if(sai1_.IsInitialized())
    {
        if(sai1_.DeInit() != SaiHandle::Result::OK)
        {
            return Result::ERR;
        }
    }
    if(sai2_.IsInitialized())
    {
        if(sai2_.DeInit() != SaiHandle::Result::OK)
        {
            return Result::ERR;
        }
    }
    return Result::OK;
}

AudioHandle::Result
AudioHandle::Impl::Start(AudioHandle::AudioCallback callback)
{
    // Get instance of object
    if(sai2_.IsInitialized() && sai2_enabled_)
    {
        // Start stream with no callback. Data will be filled externally.
        sai2_.StartDma(
            buff_rx_[1],
            buff_tx_[1],
            config_.blocksize,
            nullptr);
    }
    sai1_.StartDma(buff_rx_[0],
                   buff_tx_[0],
                   config_.blocksize,
                   audio_handle.InternalCallbackDeinterleaving);
    callback_             = (void*)callback;
    interleaved_callback_ = nullptr;
    return Result::OK;
}

AudioHandle::Result
AudioHandle::Impl::Start(AudioHandle::InterleavingAudioCallback callback)
{
    // Get instance of object
    sai1_.StartDma(buff_rx_[0],
                   buff_tx_[0],
                   config_.blocksize,
                   audio_handle.InternalCallback);
    interleaved_callback_ = (void*)callback;
    callback_             = nullptr;
    return Result::OK;
}

void AudioHandle::Impl::EnableExternal(bool on)
{
    sai2_enabled_ = on;
    // The callback keeps reading this buffer: silence instead of the last block over and over
    if(!on && buff_rx_[1] != nullptr)
        memset(buff_rx_[1], 0, kAudioDoubleBufferSize[1] * sizeof(int32_t));
}

AudioHandle::Result AudioHandle::Impl::Stop()
{
    if(sai1_.IsInitialized())
        sai1_.StopDma();
    if(sai2_.IsInitialized())
        sai2_.StopDma();
    return Result::OK;
}

AudioHandle::Result
AudioHandle::Impl::ChangeCallback(AudioHandle::AudioCallback callback)
{
    if(callback != nullptr)
    {
        callback_             = (void*)callback;
        interleaved_callback_ = nullptr;
        return Result::OK;
    }
    else
    {
        return Result::ERR;
    }
}

AudioHandle::Result AudioHandle::Impl::ChangeCallback(
    AudioHandle::InterleavingAudioCallback callback)
{
    if(callback != nullptr)
    {
        interleaved_callback_ = (void*)callback;
        callback_             = nullptr;
        return Result::OK;
    }
    else
    {
        return Result::ERR;
    }
}

AudioHandle::Result
AudioHandle::Impl::SetSampleRate(SaiHandle::Config::SampleRate samplerate)
{
    config_.samplerate = samplerate;
    if(sai1_.IsInitialized())
    {
        // Set, and reinit
        SaiHandle::Config cfg;
        cfg    = sai1_.GetConfig();
        cfg.sr = config_.samplerate;
        if(sai1_.Init(cfg) != SaiHandle::Result::OK)
        {
            return Result::ERR;
        }
    }
    if(sai2_.IsInitialized())
    {
        // Set, and reinit
        SaiHandle::Config cfg;
        cfg    = sai2_.GetConfig();
        cfg.sr = config_.samplerate;
        if(sai2_.Init(cfg) != SaiHandle::Result::OK)
        {
            return Result::ERR;
        }
    }
    return Result::OK;
}

// Separate functions for interleaved/deinterleaving callback.
// interleaved callback only works for SAI_1 (internal codec).
void AudioHandle::Impl::InternalCallback(int32_t* in, int32_t* out, size_t framebuffer_size)
{
    // Convert from sai format to float, and call user callback
    size_t chns = audio_handle.GetChannels();
    
    if(chns == 0)
        return;
    
    if(! audio_handle.interleaved_callback_)
        return;

    InterleavingAudioCallback cb
        = (InterleavingAudioCallback)audio_handle.interleaved_callback_;
    float fin[framebuffer_size];
    float fout[framebuffer_size];
    
    // Convert from int to float
    for(size_t i = 0; i < framebuffer_size; ++i )
        fin[i] = (float)(in[i] << audio_handle.input_leftshift_[0]) * S322F_SCALE * audio_handle.postgain_recip_;

    // To daisy seed audio callback
    cb(fin, fout, framebuffer_size);
    
    // Convert from float to int
    for(size_t i = 0; i < framebuffer_size; ++i ) {
        //output adjust
        float fout_limited = fout[i] * audio_handle.output_adjust_;
        //range limiting
        fout_limited = fout_limited <= FBIPMIN ? FBIPMIN : fout_limited;
        fout_limited = fout_limited >= FBIPMAX ? FBIPMAX : fout_limited;
        //conversion
        out[i] = (int32_t)(fout_limited * audio_handle.output_float2int_[0]);
    }
}

// Copy in blocks of 8 words (LDM/STM). The DMA buffers are non-cacheable (D2 SRAM), where one load per
// word is slow: the input reads the whole half-buffer this way first (measured: ~9200 -> ~6200 cycles per
// block for 10 channels at blocksize 48). The output writes directly: staging it through a copy was slower.
static inline void CopyWords(int32_t* __restrict dst, const int32_t* __restrict src, size_t n)
{
    size_t i = 0;
    for(; i + 8 <= n; i += 8)
    {
        asm volatile("ldmia %0, {r4-r6, r8-r12}\n\tstmia %1, {r4-r6, r8-r12}"
                     :
                     : "r"(src + i), "r"(dst + i)
                     : "r4", "r5", "r6", "r8", "r9", "r10", "r11", "r12", "memory");
    }
    for(; i < n; ++i)
        dst[i] = src[i];
}

// int32 -> float in [-1, 1) in one instruction: the same bits as (float)x * 2^-31.
static inline float Q31ToFloat(int32_t x)
{
    float f;
    memcpy(&f, &x, sizeof f);
    asm("vcvt.f32.s32 %0, %0, #31" : "+t"(f));
    return f;
}

// float -> int32, rounded towards zero. The instruction saturates and turns NaN into 0; a C cast leaves both undefined.
static inline int32_t FloatToInt(float f)
{
    int32_t x;
    asm("vcvt.s32.f32 %0, %0" : "+t"(f));
    memcpy(&x, &f, sizeof x);
    return x;
}

// The same bits as FloatToInt(f * 2^31), in one instruction.
static inline int32_t FloatToQ31(float f)
{
    int32_t x;
    asm("vcvt.s32.f32 %0, %0, #31" : "+t"(f));
    memcpy(&x, &f, sizeof x);
    return x;
}

// Interleaved SAI samples <-> one float buffer per channel.
// Loops over frame and channel instead of i / chns and i % chns per sample (a run-time division):
// fixed channel counts (2 = Seed codec, 8 = TDM) let the compiler unroll the channel loop.
// Each sample goes through exactly the same arithmetic as before, so the output is bit-identical.
template <size_t N>
static inline void DeinterleaveInputN(const int32_t* __restrict src,
                                      float* const*            dst,
                                      size_t                   frames,
                                      size_t                   chns,
                                      int32_t                  shift,
                                      float                    scale)
{
    const size_t n = N ? N : chns;
    for(size_t f = 0; f < frames; ++f, src += n)
        for(size_t c = 0; c < n; ++c)
            dst[c][f] = (float)(src[c] << shift) * scale;
}

// 32 bit samples at unity gain (the TDM codecs)
template <size_t N>
static inline void DeinterleaveQ31(const int32_t* __restrict src, float* const* dst, size_t frames)
{
    for(size_t f = 0; f < frames; ++f, src += N)
        for(size_t c = 0; c < N; ++c)
            dst[c][f] = Q31ToFloat(src[c]);
}

static inline void DeinterleaveInput(const int32_t* src,
                                     float* const*  dst,
                                     size_t         size,
                                     size_t         chns,
                                     int32_t        shift,
                                     float          scale)
{
    if(chns == 0)
        return;
    // One half DMA buffer at most; static (not on the interrupt stack) and shared by both SAIs,
    // which are converted one after the other in the audio interrupt.
    static int32_t raw[kAudioMaxBufferSize];
    const size_t   frames = size / chns;
    CopyWords(raw, src, frames * chns);
    if(chns == 8 && shift == 0 && scale == S322F_SCALE)
        return DeinterleaveQ31<8>(raw, dst, frames);
    switch(chns)
    {
        case 2: DeinterleaveInputN<2>(raw, dst, frames, chns, shift, scale); break;
        case 8: DeinterleaveInputN<8>(raw, dst, frames, chns, shift, scale); break;
        default: DeinterleaveInputN<0>(raw, dst, frames, chns, shift, scale); break;
    }
}

// The range is limited after the conversion, on integers: that takes about half the time of two float compares per
// sample. The result is the same, bit for bit: rounding never changes the order of two values, so limiting before or after
// makes no difference, and a value too large for an int32 saturates in the conversion.
// kUnity: adjust is 1. kQ31: also float2int is 2^31.
template <size_t N, bool kUnity, bool kQ31>
static inline void InterleaveOutputN(float* const*       src,
                                     int32_t* __restrict dst,
                                     size_t              frames,
                                     size_t              chns,
                                     float               adjust,
                                     float               float2int)
{
    const size_t  n  = N ? N : chns;
    const int32_t lo = FloatToInt(FBIPMIN * float2int);
    const int32_t hi = FloatToInt(FBIPMAX * float2int);
    for(size_t f = 0; f < frames; ++f, dst += n)
        for(size_t c = 0; c < n; ++c)
        {
            const float v = src[c][f];
            int32_t     x = kQ31 ? FloatToQ31(v) : FloatToInt((kUnity ? v : v * adjust) * float2int);
            x             = x < lo ? lo : x;
            x             = x > hi ? hi : x;
            dst[c]        = x;
        }
}

static inline void InterleaveOutput(float* const* src,
                                    int32_t*      dst,
                                    size_t        size,
                                    size_t        chns,
                                    float         adjust,
                                    float         float2int)
{
    if(chns == 0)
        return;
    const size_t frames = size / chns;
    const bool unity = adjust == 1.f;
    if(chns == 8 && unity && float2int == F2S32_SCALE)
        InterleaveOutputN<8, true, true>(src, dst, frames, chns, adjust, float2int);
    else if(chns == 2 && unity)
        InterleaveOutputN<2, true, false>(src, dst, frames, chns, adjust, float2int);
    else
        InterleaveOutputN<0, false, false>(src, dst, frames, chns, adjust, float2int);
}

void AudioHandle::Impl::InternalCallbackDeinterleaving(int32_t* in, int32_t* out, size_t framebuffer_size)
{
    // Convert from sai format to float, and call user callback
    const size_t chns = audio_handle.GetChannels();
    
    if(chns == 0)
        return;
        
    if(! audio_handle.callback_)
        return;

    AudioCallback cb = (AudioCallback)audio_handle.callback_;
    
    // Which half of the sai 2 buffers belongs to this block: the same half as sai 1. Both SAIs run from the same
    // clock and start right after each other with the same blocksize, so they stay in step.
    // Don't use sai2_.GetOffset() here: the sai 2 DMA interrupt sets it only a few us away from this interrupt. When
    // another interrupt (USB, UART) delays both, sai 1 goes first (lower IRQ number) and the offset is still that of
    // the previous block: one block goes to the wrong half, a click on all sai 2 channels.
    const bool second_half      = in != audio_handle.buff_rx_[0];
    size_t buffer_offset_2      = (audio_handle.sai2_.IsInitialized() && second_half) ? audio_handle.sai2_.GetBuffsize() / 2 : 0;
    // function parameters, but for sai 2.
    int32_t* sai_2_in           = (audio_handle.sai2_.IsInitialized() ? audio_handle.buff_rx_[1] : nullptr) + buffer_offset_2;
    int32_t* sai_2_out          = (audio_handle.sai2_.IsInitialized() ? audio_handle.buff_tx_[1] : nullptr) + buffer_offset_2;
    size_t frame_size_2         = (audio_handle.sai2_.IsInitialized() ? audio_handle.sai2_.GetBuffsize() : 0) / 2;

    // Prepare IO buffers for Daisy callback.
    size_t blocksize = audio_handle.config_.blocksize;
    size_t total_framebuffer_size     = blocksize * chns;
    float  finbuff[total_framebuffer_size], foutbuff[total_framebuffer_size];
    float* fin[chns];
    float* fout[chns];
    fin[0]  = finbuff;
    fout[0] = foutbuff;
    for (size_t i = 1; i<chns; ++i) {
        fin[i]  = fin[i - 1] + blocksize;
        fout[i] = fout[i - 1] + blocksize;
    }
    
    // Deinterleave and scale from input
    const size_t chns_1 = (size_t)audio_handle.sai1_.GetConfig().channel_amount;
    const size_t chns_2 = chns - chns_1;
    const float input_total_scale_recip = S322F_SCALE * audio_handle.postgain_recip_;
    const float output_adjust           = audio_handle.output_adjust_;

    // sai 1 input
    if (audio_handle.sai1_.IsInitialized())
        DeinterleaveInput(in, fin, framebuffer_size, chns_1,
                          audio_handle.input_leftshift_[0], input_total_scale_recip);

    // sai 2 input
    if (audio_handle.sai2_.IsInitialized())
        DeinterleaveInput(sai_2_in, fin + chns_1, frame_size_2, chns_2,
                          audio_handle.input_leftshift_[1], input_total_scale_recip);

    // To daisy seed audio callback
    cb(fin, fout, blocksize);

    // Reinterleave and scale for output
    // sai 1
    if (audio_handle.sai1_.IsInitialized())
        InterleaveOutput(fout, out, framebuffer_size, chns_1,
                         output_adjust, audio_handle.output_float2int_[0]);

    // sai 2
    if (audio_handle.sai2_.IsInitialized())
        InterleaveOutput(fout + chns_1, sai_2_out, frame_size_2, chns_2,
                         output_adjust, audio_handle.output_float2int_[1]);
}

// ================================================================
// SaiHandle -> SaiHandle::Pimpl
// ================================================================

AudioHandle::Result AudioHandle::Init(const Config& config, SaiHandle sai)
{
    // Figure out proper pattern for singleton behavior here.
    pimpl_ = &audio_handle;
    return pimpl_->Init(config, sai);
}

AudioHandle::Result
AudioHandle::Init(const Config& config, SaiHandle sai1, SaiHandle sai2)
{
    // Figure out proper pattern for singleton behavior here.
    pimpl_ = &audio_handle;
    return pimpl_->Init(config, sai1, sai2);
}

AudioHandle::Result AudioHandle::DeInit()
{
    return pimpl_->DeInit();
}

const AudioHandle::Config& AudioHandle::GetConfig() const
{
    return pimpl_->config_;
}

size_t AudioHandle::GetChannels() const
{
    return pimpl_->GetChannels();
}

AudioHandle::Result AudioHandle::SetBlockSize(size_t size)
{
    return pimpl_->SetBlockSize(size);
}

float AudioHandle::GetSampleRate()
{
    return pimpl_->GetSampleRate();
}

AudioHandle::Result
AudioHandle::SetSampleRate(SaiHandle::Config::SampleRate samplerate)
{
    return pimpl_->SetSampleRate(samplerate);
}

void AudioHandle::EnableExternal(bool on)
{
    pimpl_->EnableExternal(on);
}

AudioHandle::Result AudioHandle::Start(AudioCallback callback)
{
    return pimpl_->Start(callback);
}

AudioHandle::Result AudioHandle::Start(InterleavingAudioCallback callback)
{
    return pimpl_->Start(callback);
}

AudioHandle::Result AudioHandle::Stop()
{
    return pimpl_->Stop();
}

AudioHandle::Result AudioHandle::ChangeCallback(AudioCallback callback)
{
    return pimpl_->ChangeCallback(callback);
}

AudioHandle::Result
AudioHandle::ChangeCallback(InterleavingAudioCallback callback)
{
    return pimpl_->ChangeCallback(callback);
}

AudioHandle::Result AudioHandle::SetPostGain(float val)
{
    return pimpl_->SetPostGain(val);
}

AudioHandle::Result AudioHandle::SetOutputCompensation(float val)
{
    return pimpl_->SetOutputCompensation(val);
}

float AudioHandle::Impl::GetScalingFloat2Int(SaiHandle::Config::BitDepth bd)
{
    float scaling;

    switch (bd)
    {
    case SaiHandle::Config::BitDepth::SAI_16BIT:
    case SaiHandle::Config::BitDepth::SAI_16BIT_EXT:
        scaling = F2S16_SCALE;
    break;
    case SaiHandle::Config::BitDepth::SAI_24BIT:
        scaling = F2S24_SCALE - 1.f;
    break;
    case SaiHandle::Config::BitDepth::SAI_32BIT:
    default:
        scaling = F2S32_SCALE;
    break;
    }

    return scaling;
}

int32_t AudioHandle::Impl::GetLeftshiftInput(SaiHandle::Config::BitDepth bd)
{
    int32_t left_shift;

    switch (bd)
    {
    case SaiHandle::Config::BitDepth::SAI_16BIT:
    case SaiHandle::Config::BitDepth::SAI_16BIT_EXT:
        left_shift = 16;
    break;
    case SaiHandle::Config::BitDepth::SAI_24BIT:
        left_shift = 8;
    break;
    case SaiHandle::Config::BitDepth::SAI_32BIT:
    default:
        left_shift = 0;
    break;
    }

    return left_shift;
}

} // namespace daisy
