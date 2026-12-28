#ifndef daisy_ak5554_ak4438_h
#define daisy_ak5554_ak4438_h

#include "daisy_seed.h"
#include "per/i2c.h"

namespace daisy {

struct CodecAk5554Ak4438 {
    // 7-bit I2C addresses: since v8 WriteDataAtAddress/ReadDataAtAddress shift them left themselves
    enum Device {
        AK5554      = 0x11,//ADC chan 1 to 4
        AK4438      = 0x10,//DAC chan 1 to 8
    };

    struct AK5554 {
    enum Register {
        POWER_MANAGEMENT_1  = 0x00,
        POWER_MANAGEMENT_2,
        CONTROL_1,
        CONTROL_2,
        CONTROL_3,
        DSD,
        TEST_1,
        TEST_2,
    };
    };

    struct AK4438{
    enum Register {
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
    };

    struct DeviceRegister {
        uint8_t deviceAddress;
        uint8_t registerAddress;
        uint8_t registerData;
    };

    inline static DeviceRegister adc_register_data[] = {
    //  {device adress,   register adress,    register data},

        {Device::AK5554,  AK5554::Register::POWER_MANAGEMENT_1, 0b11111111},
        {Device::AK5554,  AK5554::Register::POWER_MANAGEMENT_2, 0b00000000},
        {Device::AK5554,  AK5554::Register::CONTROL_1,          0b00110100},
        {Device::AK5554,  AK5554::Register::CONTROL_2,          0b01000000},
        {Device::AK5554,  AK5554::Register::CONTROL_3,          0b00000000},
        {Device::AK5554,  AK5554::Register::DSD,                0b00000000},
        // {Device::AK5554,  AK5554::Register::TEST_1,             0b00000000},
        // {Device::AK5554,  AK5554::Register::TEST_2,             0b00000000},
    };

    inline static DeviceRegister dac_register_data[] = {
    //  {device adress,     register adress,    register data},

        {Device::AK4438,      AK4438::Register::CONTROL_1,          0b10001100},
        {Device::AK4438,      AK4438::Register::CONTROL_2,          0b00100010},
        {Device::AK4438,      AK4438::Register::CONTROL_3,          0b00000000},
        {Device::AK4438,      AK4438::Register::L1CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438::Register::R1CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438::Register::CONTROL_4,          0b00000000},
        {Device::AK4438,      AK4438::Register::CONTROL_6,          0b00000001},
        {Device::AK4438,      AK4438::Register::CONTROL_7,          0b00000000},
        {Device::AK4438,      AK4438::Register::CONTROL_8,          0b10001101},
        {Device::AK4438,      AK4438::Register::CONTROL_9,          0b00001100},
        {Device::AK4438,      AK4438::Register::CONTROL_10,         0b00000000},
        {Device::AK4438,      AK4438::Register::CONTROL_11,         0b00000000},
        {Device::AK4438,      AK4438::Register::CONTROL_12,         0b01010000},
        {Device::AK4438,      AK4438::Register::L2CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438::Register::R2CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438::Register::L3CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438::Register::R3CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438::Register::L4CH_ATT,           0b11111111},
        {Device::AK4438,      AK4438::Register::R4CH_ATT,           0b11111111},
    };

    void Init_1() {
        i2c_bus_init();
    }

    void Init_2() {
        // Wacht op PLL stabilisatie van de ADAU1979 ADC. Max 10 ms. 20 ms voor de zekerheid.
        System::Delay(20);
        i2c_transmit(adc_register_data, sizeof(adc_register_data) / sizeof(adc_register_data[0]));
        i2c_transmit(dac_register_data, sizeof(dac_register_data) / sizeof(dac_register_data[0]));
        System::Delay(20);

        // Reset adc
        DeviceRegister ak5554_reset = {Device::AK5554, AK5554::Register::POWER_MANAGEMENT_2, 0b00000001};
        i2c_transmit(&ak5554_reset, 1);
        // Reset dac, prevents digital startup noise
        DeviceRegister ak4438_reset = {Device::AK4438, AK4438::Register::CONTROL_1, 0b10001101};
        i2c_transmit(&ak4438_reset, 1);
    }

    private:
    I2CHandle i2c_handle;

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

struct DaisyAk5554Ak4438 {
    DaisySeed seed;
    CodecAk5554Ak4438 codec;

    void Init() {
	    seed.Init(); //this inits seed
        codec.Init_1();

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

        // Can be different but sync polarity needs to be the same (both active high or active low).
        sai_2_config.a_protocol      = SaiHandle::Config::Protocol::TDM_ACTIVE_HIGH_MSB;
        sai_2_config.b_protocol      = SaiHandle::Config::Protocol::TDM_ACTIVE_HIGH_MSB;

        sai_2_config.pin_config.fs   = seed::D27;
        sai_2_config.pin_config.mclk = seed::D24;
        sai_2_config.pin_config.sck  = seed::D28;
        sai_2_config.pin_config.sa   = seed::D26;
        sai_2_config.pin_config.sb   = seed::D25;

        seed.InitExternal(sai_2_config); // this inits the external audio interface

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
        seed.StartAudio(cb);
        codec.Init_2();
    }
};

}

#endif