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

    // The AK4438 output stage reads ~2.5 dB low compared with the Seed codec
    // outputs and the AK4438 cannot boost (ATT max = 0 dB). Multiply
    // out[2..9] by this in the audio callback to match out[0..1].
    static constexpr float DAC_MAKEUP_GAIN = 1.33f;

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

    // Before the clocks start or change: the DAC registers, with the DAC held in reset
    void Init_1(bool bus = true) {
        if ( bus ) i2c_bus_init();
        i2c_transmit(dac_register_data, sizeof(dac_register_data) / sizeof(dac_register_data[0]));
        System::Delay(10);
    }

    void Init_2() {
        // Wacht op PLL stabilisatie van de ADAU1979 ADC. Max 10 ms. 20 ms voor de zekerheid.
        System::Delay(20);

        // Init adc through I2C.
        i2c_transmit(adc_register_data, sizeof(adc_register_data) / sizeof(adc_register_data[0]));
        // Reset dac, prevents digital startup noise
        DeviceRegister ak4438_reset = {Device::AK4438, AK4438_register::CONTROL_1, (uint8_t)(dac_control_1 | 1)};
        i2c_transmit(&ak4438_reset, 1);

        // System::Delay(100);
        // ak4438_reset = {Device::AK4438, AK4438_register::CONTROL_1, 0b10001100};
        // i2c_transmit(&ak4438_reset, 1);

        // System::Delay(100);
        // ak4438_reset = {Device::AK4438, AK4438_register::CONTROL_1, 0b10001101};
        // i2c_transmit(&ak4438_reset, 1);
    }

    // The I2C pull-ups are on the codec boards, at their own 3V3: both lines high means that supply is on. Only reliable while the SAI
    // pins are released, because those feed the codec supply through the protection diodes of the codecs (measured: 2.16 V).
    static bool LinesHigh() {
        return HAL_GPIO_ReadPin(GetHALPort(seed::D11), GetHALPin(seed::D11)) == GPIO_PIN_SET
            && HAL_GPIO_ReadPin(GetHALPort(seed::D12), GetHALPin(seed::D12)) == GPIO_PIN_SET;
    }

    // Starts the bus again as well: lines that rose while the supply came up can leave the peripheral waiting forever
    void BusInit() { i2c_bus_init(); }

    static constexpr int kDevices = 3;
    // Does this codec answer? With `configured`: and does it still hold what we wrote (not so after a power dip)?
    bool Answers(int k, bool configured = false) {
        static const uint8_t address[kDevices] = {Device::AK4438, Device::ADAU1979_1, Device::ADAU1979_2};
        const uint8_t reg = k == 0 ? (uint8_t)AK4438_register::CONTROL_1 : (uint8_t)ADAU1979_register::SAI_CTRL0;
        uint8_t is = 0;
        if ( !LinesHigh() || i2c_handle.ReadDataAtAddress(address[k], reg, 1, &is, 1, 250) != I2CHandle::Result::OK ) return false;
        if ( !configured ) return true;
        if ( k == 0 ) return is == (uint8_t)(dac_control_1 | 1);
        for ( const DeviceRegister & r : adc_register_data )
            if ( r.deviceAddress == address[k] && r.registerAddress == reg ) return is == r.registerData;
        return true;
    }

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

    void i2c_transmit(DeviceRegister* device_registers, size_t register_amount) {
        for ( size_t r = 0; r < register_amount; ++r )  {
            DeviceRegister reg = device_registers[r];

            i2c_handle.WriteDataAtAddress(
                reg.deviceAddress,
                reg.registerAddress,
                1,
                & reg.registerData,
                1,
                250
            );
        }
    }
};

// The codec boards have their own supply. While that is off, the SAI pins must not drive them: that half powers the AK4438, which then
// hangs when the supply comes up, until the supply has been off again. So the pins are only connected, and SAI2 only runs, while the
// codecs have power. The audio callback always runs, on SAI1. Call PollCodecs() from the main loop to follow the supply.
struct DaisyDxcMother {
    DaisySeed seed;
    CodecDxcMother codec;
    bool codecs_on = false;             // connected and configured

    // boost: de processor op 480 MHz in plaats van 400 MHz (zie DaisySeed::Init)
    void Init(bool boost = false) {
	    seed.Init(boost); //this inits seed
        codec.BusInit();
        codecs_on = CodecsPowered();
        if ( codecs_on ) codec.Init_1(false);

        /**
         * Config External Codec.
         * All of these variable members must be initialized, otherwise they are undefined.
         *  */
        SaiHandle::Config sai_2_config;
        sai_2_config.periph          = SaiHandle::Config::Peripheral::SAI_2;
        sai_2_config.sr              = SaiHandle::Config::SampleRate::SAI_48KHZ;
        sai_2_config.bit_depth       = SaiHandle::Config::BitDepth::SAI_32BIT;
        sai_2_config.channel_amount  = SaiHandle::Config::ChannelAmount::CH_AMT_8;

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
        ConnectPins(codecs_on);
        seed.EnableExternalAudio(codecs_on);

        seed.SetAudioBlockSize(48); // number of samples handled per callback
        seed.SetAudioSampleRate(sai_2_config.sr);
    }

    void SetAudioBlockSize(size_t size) {
        seed.SetAudioBlockSize(size);
    }

    void SetAudioSampleRate(SaiHandle::Config::SampleRate sr) {
        seed.SetAudioSampleRate(sr);
    }

    void StartAudio(AudioHandle::AudioCallback cb) {
        cb_ = cb;
        seed.StartAudio(cb);
        if ( codecs_on ) FinishCodecs();
    }

    // From the main loop, after StartAudio(). Connects the codecs when their supply comes up, releases the pins when it is gone.
    // Takes ~40 ms when connecting, otherwise at most one short I2C read. True: the audio was stopped and started again (well under 1 ms).
    bool PollCodecs(uint32_t now) {
        if ( codecs_on ) {
            if ( now - since_ < 300 ) return false;
            since_ = now;
            next_ = (next_ + 1) % CodecDxcMother::kDevices;
            if ( !(present_ & (1 << next_)) ) return false;           // was already silent, or not as written, when we connected
            if ( codec.Answers(next_, true) ) { missed_[next_] = 0; return false; }
            if ( ++missed_[next_] < 2 ) return false;
            SwitchCodecs(false);
            wait_ = 1000;                                       // let the codec supply drain
            return true;
        }
        if ( !CodecDxcMother::LinesHigh() ) { since_ = now; wait_ = 100; return false; }
        if ( now - since_ < wait_ ) return false;
        since_ = now; wait_ = 1000;
        codec.BusInit();
        if ( !CodecsPowered() ) return false;
        codec.Init_1(false);
        SwitchCodecs(true);
        FinishCodecs();
        return true;
    }

    // Another sample rate and block size while running. Stops the audio; call StartAudio() afterwards.
    // False if the codecs or the audio buffers don't support it (nothing changes then).
    bool ChangeAudio(SaiHandle::Config::SampleRate sr, size_t blocksize) {
        if ( !CodecDxcMother::Supports(sr) || blocksize < 1 || blocksize > 128 ) return false;
        seed.StopAudio();
        codec.SetSampleRate(sr);
        if ( codecs_on ) codec.Init_1(false);
        seed.SetAudioSampleRate(sr);
        seed.SetAudioBlockSize(blocksize);
        return true;
    }

    private:
    uint32_t since_ = 0, wait_ = 100;
    int      next_ = 0;
    AudioHandle::AudioCallback cb_ = nullptr;
    uint8_t  present_ = 0, missed_[CodecDxcMother::kDevices] = {};

    // SAI2 can only stop while its pins are connected, so: stop, switch the pins, start
    void SwitchCodecs(bool on) {
        seed.StopAudio();
        ConnectPins(on);
        seed.EnableExternalAudio(on);
        codecs_on = on;
        if ( cb_ ) seed.StartAudio(cb_);
    }

    bool CodecsPowered() {
        for ( int k = 0; k < CodecDxcMother::kDevices; k++ ) if ( codec.Answers(k) ) return true;
        return false;
    }

    void FinishCodecs() {
        codec.Init_2();
        present_ = 0;
        for ( int k = 0; k < CodecDxcMother::kDevices; k++ ) {
            missed_[k] = 0;
            if ( codec.Answers(k, true) ) present_ |= 1 << k;
        }
    }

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