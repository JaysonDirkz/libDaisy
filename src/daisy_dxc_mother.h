#ifndef daisy_dxc_mother_h
#define daisy_dxc_mother_h

#include "daisy_seed.h"
#include "per/i2c.h"

namespace daisy {

struct CodecDxcMother {
    // 7-bit I2C addresses: since v8 WriteDataAtAddress/ReadDataAtAddress shift them left themselves
    enum Device {
        ADAU1979_1  = 0x11,//ADC chan 1 to 4
        ADAU1979_2  = 0x31,//ADC chan 5 to 8
        AK4438      = 0x10,//DAC chan 1 to 8
    };

    enum ADAU1979_register {
        M_POWER         = 0x00,
        PLL_CONTROL,
        // RESERVED,
        // RESERVED,
        BLOCK_POWER_SAI = 0x04,
        SAI_CTRL0,
        SAI_CTRL1,
        SAI_CMAP12,
        SAI_CMAP34,
        SAI_OVERTEMP,
        POSTADC_GAIN1,
        POSTADC_GAIN2,
        POSTADC_GAIN3,
        POSTADC_GAIN4,
        MISC_CONTROL,
        // RESERVED,
        // RESERVED,
        // RESERVED,
        // RESERVED,
        // RESERVED,
        // RESERVED,
        // RESERVED,
        // RESERVED,
        // RESERVED,
        // RESERVED,
        ASDC_CLIP       = 0x19,
        DC_HPF_CAL      = 0x1A
    };

    enum AK4438_register {
        CONTROL_1         = 0x00,
        CONTROL_2,
        CONTROL_3,
        L1CH_ATT,
        R1CH_ATT,
        CONTROL_4,
        // -
        CONTROL_6         = 0x07,
        CONTROL_7,
        // -
        CONTROL_8         = 0x0A,
        CONTROL_9,
        CONTROL_10,
        CONTROL_11,
        CONTROL_12,
        L2CH_ATT,
        R2CH_ATT,
        L3CH_ATT,
        R3CH_ATT,
        L4CH_ATT,
        R4CH_ATT
    };

    struct DeviceRegister {
        uint8_t deviceAddress;
        uint8_t registerAddress;
        uint8_t registerData;
    };

    // ADAU1979 post-ADC gain: 0xA0 = 0 dB, each code lower adds 0.375 dB.
    // The input stage (0.24x, single-ended into a 12.72 Vpp differential
    // full scale) reads ~2.5 dB low compared with the Seed codec inputs;
    // 0x99 = +2.625 dB makes in[2..9] match in[0..1]. Costs no headroom:
    // single-ended drive already tops out at -6.16 dBFS.
    static constexpr uint8_t POSTADC_GAIN = 0x99;

    inline static DeviceRegister adc_register_data[] = {
    //  {device adress,   register adress,    register data},

        {Device::ADAU1979_1,    ADAU1979_register::M_POWER,            0b00000001},
        {Device::ADAU1979_1,    ADAU1979_register::PLL_CONTROL,        0b01000011},
        // {Device::DEVICE_1_CHAN_1_TO_4, BLOCK_POWER_SAI,    0b00111111},
        {Device::ADAU1979_1,    ADAU1979_register::SAI_CTRL0,          0b00011010},
        {Device::ADAU1979_1,    ADAU1979_register::SAI_CTRL1,          0b00001000},
        {Device::ADAU1979_1,    ADAU1979_register::SAI_CMAP12,         0b00010000},
        {Device::ADAU1979_1,    ADAU1979_register::SAI_CMAP34,         0b00110010},
        {Device::ADAU1979_1,    ADAU1979_register::POSTADC_GAIN1,      POSTADC_GAIN},
        {Device::ADAU1979_1,    ADAU1979_register::POSTADC_GAIN2,      POSTADC_GAIN},
        {Device::ADAU1979_1,    ADAU1979_register::POSTADC_GAIN3,      POSTADC_GAIN},
        {Device::ADAU1979_1,    ADAU1979_register::POSTADC_GAIN4,      POSTADC_GAIN},
        {Device::ADAU1979_1,    ADAU1979_register::DC_HPF_CAL,         0b00000000},

        {Device::ADAU1979_2,    ADAU1979_register::M_POWER,            0b00000001},
        {Device::ADAU1979_2,    ADAU1979_register::PLL_CONTROL,        0b01000011},
        // {ADAU1979_2, BLOCK_POWER_SAI,    0b00111111},
        {Device::ADAU1979_2,    ADAU1979_register::SAI_CTRL0,          0b00011010},
        {Device::ADAU1979_2,    ADAU1979_register::SAI_CTRL1,          0b00001000},
        {Device::ADAU1979_2,    ADAU1979_register::SAI_CMAP12,         0b01010100},
        {Device::ADAU1979_2,    ADAU1979_register::SAI_CMAP34,         0b01110110},
        {Device::ADAU1979_2,    ADAU1979_register::POSTADC_GAIN1,      POSTADC_GAIN},
        {Device::ADAU1979_2,    ADAU1979_register::POSTADC_GAIN2,      POSTADC_GAIN},
        {Device::ADAU1979_2,    ADAU1979_register::POSTADC_GAIN3,      POSTADC_GAIN},
        {Device::ADAU1979_2,    ADAU1979_register::POSTADC_GAIN4,      POSTADC_GAIN},
        {Device::ADAU1979_2,    ADAU1979_register::DC_HPF_CAL,         0b00000000},
    };

    inline static DeviceRegister dac_register_data[] = {
    //  {device adress,     register adress,    register data},

        {Device::AK4438,      AK4438_register::CONTROL_1,          0b10001100},
        {Device::AK4438,      AK4438_register::CONTROL_2,          0b00100010},
        {Device::AK4438,      AK4438_register::CONTROL_3,          0b00000000},
        {Device::AK4438,      AK4438_register::L1CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438_register::R1CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438_register::CONTROL_4,          0b00000000},
        {Device::AK4438,      AK4438_register::CONTROL_6,          0b00000001},
        {Device::AK4438,      AK4438_register::CONTROL_7,          0b00000000},
        {Device::AK4438,      AK4438_register::CONTROL_8,          0b10001101},
        {Device::AK4438,      AK4438_register::CONTROL_9,          0b00001100},
        {Device::AK4438,      AK4438_register::CONTROL_10,         0b00000000},
        {Device::AK4438,      AK4438_register::CONTROL_11,         0b00000000},
        {Device::AK4438,      AK4438_register::CONTROL_12,         0b01010000},
        {Device::AK4438,      AK4438_register::L2CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438_register::R2CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438_register::L3CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438_register::R3CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438_register::L4CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438_register::R4CH_ATT,           0b11111111},
    };

    using SampleRate = SaiHandle::Config::SampleRate;

    // Sample rates the codecs support on this board. 192 kHz is not one of them: the AK4438 takes only
    // 4 channels per data line there, and all 8 are on one line.
    static bool Supports(SampleRate sr) {
        return sr == SampleRate::SAI_16KHZ || sr == SampleRate::SAI_32KHZ
            || sr == SampleRate::SAI_48KHZ || sr == SampleRate::SAI_96KHZ;
    }

    // Register values that depend on the sample rate. MCLK is 512 * fs, at 96 kHz 256 * fs (see sai.cpp).
    void SetSampleRate(SampleRate sr) {
        // ADAU1979: PLL for the MCLK frequency (001: 8.192 MHz, 011: 16.384 and 24.576 MHz) and the range of fs
        const uint8_t pll = sr == SampleRate::SAI_16KHZ ? 0b01000001 : 0b01000011;
        const uint8_t fs  = sr == SampleRate::SAI_16KHZ ? 0b001 : sr == SampleRate::SAI_96KHZ ? 0b011 : 0b010;
        for ( DeviceRegister & reg : adc_register_data ) {
            if ( reg.registerAddress == ADAU1979_register::PLL_CONTROL ) reg.registerData = pll;
            if ( reg.registerAddress == ADAU1979_register::SAI_CTRL0 )   reg.registerData = 0b00011000 | fs;
        }
        // AK4438: up to 48 kHz it detects the speed mode itself; double speed is set by hand (256 * fs is ambiguous)
        const bool twice = sr == SampleRate::SAI_96KHZ;
        dac_control_1 = twice ? 0b00001100 : 0b10001100;
        for ( DeviceRegister & reg : dac_register_data ) {
            if ( reg.registerAddress == AK4438_register::CONTROL_1 ) reg.registerData = dac_control_1;
            if ( reg.registerAddress == AK4438_register::CONTROL_2 ) reg.registerData = twice ? 0b00101010 : 0b00100010;
        }
    }

    // ---- the bus ----
    // The pull-ups are on the codec boards, at their own 3V3: SCL high means that supply is on. Only reliable while the SAI pins are
    // released, because those feed the codec supply through the protection diodes of the codecs (measured: 2.16 V).
    static bool SclHigh() { return HAL_GPIO_ReadPin(GetHALPort(seed::D11), GetHALPin(seed::D11)) == GPIO_PIN_SET; }
    static bool SdaHigh() { return HAL_GPIO_ReadPin(GetHALPort(seed::D12), GetHALPin(seed::D12)) == GPIO_PIN_SET; }
    static bool LinesHigh() { return SclHigh() && SdaHigh(); }

    enum class Lines { kBus, kFree, kLow };
    // kBus: the I2C peripheral has the lines. kFree: nobody here drives them. kLow: both held low, which drains what is left on the
    // supply of the codecs through their pull-ups (2k).
    static void SetLines(Lines to) {
        for ( const Pin & p : {seed::D11, seed::D12} ) {
            if ( to == Lines::kLow ) HAL_GPIO_WritePin(GetHALPort(p), GetHALPin(p), GPIO_PIN_RESET);
            GPIO_InitTypeDef init = {};
            init.Pin       = GetHALPin(p);
            init.Mode      = to == Lines::kBus ? GPIO_MODE_AF_OD : to == Lines::kLow ? GPIO_MODE_OUTPUT_OD : GPIO_MODE_INPUT;
            init.Pull      = GPIO_NOPULL;
            init.Speed     = GPIO_SPEED_FREQ_LOW;
            init.Alternate = GPIO_AF4_I2C1;
            HAL_GPIO_Init(GetHALPort(p), &init);
        }
    }

    // Starts the bus again: lines that rose while the supply came up, or a transfer that broke off, can leave the peripheral waiting
    // forever, or holding SCL low itself.
    void BusInit() {
        SetLines(Lines::kFree);
        i2c_bus_init();
        SetLines(Lines::kBus);
    }

    // A codec that was cut off halfway a byte holds SDA low until it has seen the rest of its clocks. Takes ~0.1 ms. True: both lines are high.
    bool BusClear() {
        SetLines(Lines::kFree);
        auto line = [](const Pin & p, bool high) {              // open drain
            HAL_GPIO_WritePin(GetHALPort(p), GetHALPin(p), high ? GPIO_PIN_SET : GPIO_PIN_RESET);
            System::DelayUs(5);
        };
        for ( const Pin & p : {seed::D11, seed::D12} ) {
            HAL_GPIO_WritePin(GetHALPort(p), GetHALPin(p), GPIO_PIN_SET);
            GPIO_InitTypeDef init = {};
            init.Pin  = GetHALPin(p);
            init.Mode = GPIO_MODE_OUTPUT_OD;
            init.Pull = GPIO_NOPULL;
            HAL_GPIO_Init(GetHALPort(p), &init);
        }
        for ( int k = 0; k < 9 && !SdaHigh(); k++ ) { line(seed::D11, false); line(seed::D11, true); }
        line(seed::D11, false); line(seed::D12, false); line(seed::D11, true); line(seed::D12, true);     // stop
        BusInit();
        return LinesHigh();
    }

    // ---- the codecs: 0 = AK4438, 1 and 2 = ADAU1979 ----
    static constexpr int kDevices = 3;
    static constexpr uint8_t kAll = (1 << kDevices) - 1;

    bool Answers(int k) {
        uint8_t is;
        return read(address[k], k == 0 ? (uint8_t)AK4438_register::CONTROL_1 : (uint8_t)ADAU1979_register::SAI_CTRL0, is);
    }

    // All registers, each read back. The AK4438 stays in reset until Run(). The ADAU1979 must have its clocks and a locked PLL: see
    // PowerAdc() and Locked(). Takes ~5 ms.
    bool Configure(int k) {
        if ( k == 0 ) {
            for ( const DeviceRegister & r : dac_register_data ) if ( !write(r) ) return false;
            return true;
        }
        for ( const DeviceRegister & r : adc_register_data ) if ( r.deviceAddress == address[k] && !write(r) ) return false;
        return true;
    }
    // Power and PLL of an ADAU1979; it locks within 10 ms when MCLK runs
    bool PowerAdc(int k) {
        for ( const DeviceRegister & r : adc_register_data )
            if ( r.deviceAddress == address[k] && r.registerAddress <= ADAU1979_register::PLL_CONTROL && !write(r) ) return false;
        return true;
    }
    bool Locked(int k) {
        uint8_t is;
        return read(address[k], ADAU1979_register::PLL_CONTROL, is) && (is & 0x80);
    }
    // The AK4438 out of reset, with its clocks running: prevents digital startup noise
    bool Run() { return write(dac_running()); }

    // Reads one register of codec k, another one each time: does it still hold what we wrote (not so after a power dip)?
    bool Check(int k) {
        const int n = k == 0 ? kDac : kAdc;
        int & at = at_[k];
        at = (at + 1) % n;
        for ( int t = 0; t < n && k != 0 && adc_register_data[at].deviceAddress != address[k]; t++ ) at = (at + 1) % n;
        const DeviceRegister r = k != 0 ? adc_register_data[at] : at == 0 ? dac_running() : dac_register_data[at];
        for ( int t = 0; t < 3; t++ ) {
            if ( t ) BusInit();
            if ( holds(r) ) return true;
        }
        return false;
    }

    // The last register that was not as it should be, for a debugger
    struct Error { uint8_t device, reg, want, is; bool answered; } error = {};

    private:
    I2CHandle i2c_handle;
    uint8_t dac_control_1 = 0b10001100;

    void i2c_bus_init() {
        daisy::I2CHandle::Config i2c_config;
        i2c_config.periph           = daisy::I2CHandle::Config::Peripheral::I2C_1;
        i2c_config.mode             = daisy::I2CHandle::Config::Mode::I2C_MASTER;
        i2c_config.speed            = daisy::I2CHandle::Config::Speed::I2C_400KHZ;
        i2c_config.pin_config.sda   = daisy::seed::D12;
        i2c_config.pin_config.scl   = daisy::seed::D11;

        if ( i2c_handle.Init(i2c_config) != daisy::I2CHandle::Result::OK ) {
            // Iets ging fout.
        }

        // Ready
    }

    static constexpr uint32_t kTimeout = 10;                    // ms; a transfer takes ~0.1 ms
    static constexpr int kDac = sizeof(dac_register_data) / sizeof(dac_register_data[0]);
    static constexpr int kAdc = sizeof(adc_register_data) / sizeof(adc_register_data[0]);
    inline static const uint8_t address[kDevices] = {Device::AK4438, Device::ADAU1979_1, Device::ADAU1979_2};
    int at_[kDevices] = {};

    DeviceRegister dac_running() const { return {Device::AK4438, AK4438_register::CONTROL_1, (uint8_t)(dac_control_1 | 1)}; }

    // Never with a line low: the HAL would wait 25 ms for it
    bool read(uint8_t device, uint8_t reg, uint8_t & is) {
        return LinesHigh() && i2c_handle.ReadDataAtAddress(device, reg, 1, &is, 1, kTimeout) == I2CHandle::Result::OK;
    }
    bool holds(const DeviceRegister & r) {
        uint8_t is = 0;
        const bool answered = read(r.deviceAddress, r.registerAddress, is);
        // bit 7 of PLL_CONTROL is the lock
        const uint8_t mask = r.deviceAddress != Device::AK4438 && r.registerAddress == ADAU1979_register::PLL_CONTROL ? 0x7F : 0xFF;
        if ( answered && (is & mask) == r.registerData ) return true;
        error = {r.deviceAddress, r.registerAddress, r.registerData, is, answered};
        return false;
    }
    bool write(DeviceRegister r) {
        for ( int t = 0; t < 3; t++ ) {
            if ( t ) BusInit();
            if ( LinesHigh() && i2c_handle.WriteDataAtAddress(r.deviceAddress, r.registerAddress, 1, &r.registerData, 1, kTimeout) == I2CHandle::Result::OK
                 && holds(r) ) return true;
        }
        return false;
    }
};

// The codec boards have their own supply. While that is off, the SAI pins must not drive them: that half powers the AK4438, which then
// hangs when the supply comes up, until the supply has been off again. So the pins are only connected, and SAI2 only runs, while the
// codecs have power. The audio callback always runs, on SAI1. StartAudio() connects and configures the codecs when they have power at that
// moment; PollCodecs() in the main loop follows the supply afterwards. Without PollCodecs() a synth that comes on later, or goes off,
// is not noticed (off: the pins stay connected, which can leave the AK4438 hanging).
struct DaisyDxcMother {
    // Channels in the audio callback, the same number in and out: first the Seed codec (SAI1), then the codec boards (SAI2)
    static constexpr SaiHandle::Config::ChannelAmount DXC_CHANNEL_AMOUNT = SaiHandle::Config::ChannelAmount::CH_AMT_8;
    static constexpr size_t SEED_CHANNELS = 2;
    static constexpr size_t DXC_CHANNELS  = (size_t)DXC_CHANNEL_AMOUNT;
    static constexpr size_t CHANNELS      = SEED_CHANNELS + DXC_CHANNELS;

    DaisySeed seed;
    CodecDxcMother codec;
    bool codecs_on = false;             // connected: SAI2 runs

    // What the codecs are doing, for a debugger. Bit k is codec k (0 = AK4438, 1 and 2 = ADAU1979).
    struct Status {
        uint8_t  answered = 0;          // answered when we connected
        uint8_t  good     = 0;          // configured, every register read back
        uint16_t losses   = 0;          // times the pins were released again
        uint16_t cleared  = 0;          // times a line was stuck
    } status;

    // boost: de processor op 480 MHz in plaats van 400 MHz (zie DaisySeed::Init)
    void Init(bool boost = false) {
	    seed.Init(boost); //this inits seed
        codec.BusInit();

        /**
         * Config External Codec.
         * All of these variable members must be initialized, otherwise they are undefined.
         *  */
        SaiHandle::Config sai_2_config;
        sai_2_config.periph          = SaiHandle::Config::Peripheral::SAI_2;
        sai_2_config.sr              = SaiHandle::Config::SampleRate::SAI_48KHZ;
        sai_2_config.bit_depth       = SaiHandle::Config::BitDepth::SAI_32BIT;
        sai_2_config.channel_amount  = DXC_CHANNEL_AMOUNT;

        sai_2_config.a_dir           = SaiHandle::Config::Direction::RECEIVE;
        sai_2_config.b_dir           = SaiHandle::Config::Direction::TRANSMIT;

        sai_2_config.a_protocol      = SaiHandle::Config::Protocol::TDM_ACTIVE_HIGH_I2S;
        sai_2_config.b_protocol      = SaiHandle::Config::Protocol::TDM_ACTIVE_HIGH_MSB;

        sai_2_config.pin_config.fs   = seed::D27;
        sai_2_config.pin_config.mclk = seed::D24;
        sai_2_config.pin_config.sck  = seed::D28;
        sai_2_config.pin_config.sa   = seed::D26;
        sai_2_config.pin_config.sb   = seed::D25;

        seed.InitExternal(sai_2_config); // this inits the external audio interface
        ConnectPins(false);
        seed.EnableExternalAudio(false);

        seed.SetAudioBlockSize(48); // number of samples handled per callback
        seed.SetAudioSampleRate(sai_2_config.sr);
    }

    void SetAudioBlockSize(size_t size) {
        seed.SetAudioBlockSize(size);
    }

    void SetAudioSampleRate(SaiHandle::Config::SampleRate sr) {
        seed.SetAudioSampleRate(sr);
    }

    // connect: also wait here until the codecs play, if they have power. Takes ~0.2 s, or ~1.5 s when a codec does not answer, never more
    // than kStartTimeout; without power it returns at once. connect = false returns immediately and leaves it all to PollCodecs(), for a
    // program that calls that anyway and must not wait (it then has to do so, or the codecs stay silent).
    // Connecting restarts the audio, so set your own interrupt priorities after this call.
    void StartAudio(AudioHandle::AudioCallback cb, bool connect = true) {
        cb_ = cb;
        seed.StartAudio(cb);
        if ( codecs_on ) Lock(System::GetNow());
        if ( !connect ) return;
        // the supply is there as long as SCL is high; kDrain follows a lost connection and is PollCodecs()' business
        const uint32_t start = System::GetNow();
        while ( state_ != State::kRun && state_ != State::kDrain && CodecDxcMother::SclHigh() && System::GetNow() - start < kStartTimeout ) {
            PollCodecs(System::GetNow());
            System::Delay(1);
        }
    }

    // From the main loop, after StartAudio(). Takes at most one register read (~0.1 ms) each 10 ms, and ~5 ms per codec while connecting.
    // True: the audio was stopped and started again (well under 1 ms).
    bool PollCodecs(uint32_t now) {
        switch ( state_ ) {
            case State::kDrain:
                if ( now - since_ < drain_ ) return false;
                CodecDxcMother::SetLines(CodecDxcMother::Lines::kFree);
                state_ = State::kWait;
                since_ = now;
                return false;
            case State::kWait: return Wait(now);
            case State::kLock: return Finish(now);
            default:           return Watch(now);
        }
    }

    // Another sample rate and block size while running. Stops the audio; call StartAudio() afterwards.
    // False if the codecs or the audio buffers don't support it (nothing changes then).
    bool ChangeAudio(SaiHandle::Config::SampleRate sr, size_t blocksize) {
        if ( !CodecDxcMother::Supports(sr) || blocksize < 1 || blocksize > 128 ) return false;
        seed.StopAudio();
        codec.SetSampleRate(sr);
        if ( codecs_on ) ConfigureDac();
        seed.SetAudioSampleRate(sr);
        seed.SetAudioBlockSize(blocksize);
        return true;
    }

    private:
    static constexpr int kDevices = CodecDxcMother::kDevices;
    static constexpr uint32_t kStartTimeout = 2000;     // ms; Wait() takes whoever answers after 1.5 s, the PLLs at most 0.2 s more
    // kDrain: pins released, I2C lines held low. kWait: until the supply is there and all codecs answer. kLock: clocks run, the PLLs of
    // the ADCs lock. kRun: watching.
    enum class State : uint8_t { kDrain, kWait, kLock, kRun } state_ = State::kWait;
    uint32_t since_ = 0, tick_ = 0, retry_ = 0, connected_ = 0, drain_ = 0;
    uint8_t  next_ = 0, steady_ = 0, seen_ = 0, powered_ = 0, short_ = 0;
    bool     dac_ready_ = false;
    AudioHandle::AudioCallback cb_ = nullptr;

    // SAI2 can only stop while its pins are connected, so: stop, switch the pins, start
    void SwitchCodecs(bool on) {
        seed.StopAudio();
        ConnectPins(on);
        seed.EnableExternalAudio(on);
        codecs_on = on;
        if ( cb_ ) seed.StartAudio(cb_);
    }

    // The supply is gone, or may be: release the pins at once. Longer each time if connecting does not last.
    bool Release(uint32_t now) {
        SwitchCodecs(false);
        CodecDxcMother::SetLines(CodecDxcMother::Lines::kLow);
        short_ = now - connected_ > 10000 ? 0 : short_ < 2 ? short_ + 1 : 2;
        drain_ = 500u << short_;
        status.good = status.answered = 0;
        status.losses++;
        state_ = State::kDrain;
        since_ = now;
        return true;
    }

    // Connect when all codecs answer, 5 times in a row. After 1.5 s with whoever does: one that is absent or hangs must not silence the rest.
    bool Wait(uint32_t now) {
        if ( !CodecDxcMother::SclHigh() ) {                     // no supply, or our own peripheral holds the line
            CodecDxcMother::SetLines(CodecDxcMother::Lines::kFree);
            since_ = now; steady_ = 0;
            return false;
        }
        if ( now - since_ < 100 || now - tick_ < 10 ) return false;
        tick_ = now;
        if ( !CodecDxcMother::SdaHigh() ) { Clear(); steady_ = 0; return false; }
        if ( !steady_ ) codec.BusInit();
        uint8_t all = 0;
        for ( int k = 0; k < kDevices; k++ ) all |= codec.Answers(k) << k;
        steady_ = all && all == seen_ ? steady_ + 1 : 1;
        seen_ = all;
        if ( !all ) steady_ = 0;                                // restarts the bus
        if ( steady_ < 5 || (all != CodecDxcMother::kAll && now - since_ < 1500) ) { if ( steady_ > 5 ) steady_ = 5; return false; }
        steady_ = 0;
        status.answered = all;
        connected_ = now;
        ConfigureDac();
        SwitchCodecs(true);
        Lock(now);
        return true;
    }

    void ConfigureDac() { dac_ready_ = (status.answered & 1) && codec.Configure(0); }

    void Lock(uint32_t now) {
        state_ = State::kLock;
        since_ = now;
        status.good = powered_ = 0;
        next_ = 0;
        for ( int k = 1; k < kDevices; k++ ) if ( (status.answered >> k & 1) && codec.PowerAdc(k) ) powered_ |= 1 << k;
    }

    // One codec per call. A codec that fails here gets another chance in Watch().
    bool Finish(uint32_t now) {
        if ( now - since_ < 20 ) return false;
        if ( now - since_ < 200 ) for ( int k = 1; k < kDevices; k++ ) if ( (powered_ >> k & 1) && !codec.Locked(k) ) return false;
        if ( ++next_ < kDevices ) {
            if ( (powered_ >> next_ & 1) && codec.Configure(next_) ) status.good |= 1 << next_;
            return false;
        }
        if ( dac_ready_ && codec.Run() ) status.good |= 1;
        next_ = 0;
        if ( !status.good ) return Release(now);
        state_ = State::kRun;
        retry_ = tick_ = now;
        return false;
    }

    bool Watch(uint32_t now) {
        // nobody uses the bus now, so a low line is a fault: our own peripheral, a codec halfway a byte, or the supply
        if ( !CodecDxcMother::LinesHigh() ) {
            codec.BusInit();
            status.cleared++;
            if ( !CodecDxcMother::LinesHigh() && !codec.BusClear() ) return Release(now);
            for ( int k = 0; k < kDevices; k++ ) if ( (status.good >> k & 1) && !codec.Check(k) ) return Release(now);
        }
        if ( now - tick_ < 10 ) return false;
        tick_ = now;
        do next_ = (next_ + 1) % kDevices; while ( !(status.good >> next_ & 1) );
        if ( !codec.Check(next_) ) return Release(now);
        if ( status.good == CodecDxcMother::kAll || now - retry_ < 500 ) return false;
        retry_ = now;
        for ( int k = 0; k < kDevices; k++ ) if ( !(status.good >> k & 1) ) Retry(k);
        return false;
    }

    // A codec that did not answer or did not take its registers. The others keep playing.
    void Retry(int k) {
        if ( !codec.Answers(k) ) { powered_ &= ~(1 << k); return; }
        status.answered |= 1 << k;
        if ( k == 0 ) { if ( codec.Configure(0) && codec.Run() ) status.good |= 1; return; }
        if ( !(powered_ >> k & 1) ) { if ( codec.PowerAdc(k) ) powered_ |= 1 << k; return; }         // configured next time, once it is locked
        if ( codec.Configure(k) ) status.good |= 1 << k;
    }

    void Clear() { codec.BusClear(); status.cleared++; }

    // SAI2 pins: connected as sai.cpp does it, or released (analog, no pull-up)
    static void ConnectPins(bool on) {
        const Pin pins[] = {seed::D24, seed::D25, seed::D26, seed::D27, seed::D28};
        for ( const Pin & p : pins ) {
            GPIO_TypeDef* port = GetHALPort(p);
            const uint16_t pin = GetHALPin(p);
            if ( !on ) { HAL_GPIO_DeInit(port, pin); continue; }
            GPIO_InitTypeDef init = {};
            init.Pin       = pin;
            init.Mode      = GPIO_MODE_AF_PP;
            init.Pull      = GPIO_PULLUP;
            // SCK with faster edges than MCLK. The ADCs drop a data bit a few ns before the falling edge of SCK on which it is read (also
            // between two ones). At 96 kHz, with SCK on medium, 22 wrong samples in 14 s on 8 inputs; on high none.
            init.Speed     = p == seed::D28 ? GPIO_SPEED_FREQ_HIGH : GPIO_SPEED_FREQ_MEDIUM;
            init.Alternate = p == seed::D28 ? GPIO_AF8_SAI2 : GPIO_AF10_SAI2;
            HAL_GPIO_Init(port, &init);
        }
    }
};

}

#endif