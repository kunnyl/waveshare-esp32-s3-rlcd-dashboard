#pragma once

#include <Arduino.h>
#include <driver/i2c_master.h>
#include <esp_adc/adc_oneshot.h>
#include <esp_adc/adc_cali.h>

#define SENSOR_I2C_SDA    13
#define SENSOR_I2C_SCL    14
#define SHTC3_ADDR        0x70

#define BATTERY_ADC_CHAN  ADC_CHANNEL_3

class Sensor {
public:
    Sensor();
    void begin();
    bool readTempHumid(float& temp, float& humid);
    float readBatteryVoltage();
    uint8_t readBatteryLevel();
    i2c_master_bus_handle_t getI2CBus() const { return i2c_bus_; }

private:
    i2c_master_bus_handle_t i2c_bus_;
    i2c_master_dev_handle_t i2c_dev_shtc3_;
    adc_oneshot_unit_handle_t adc1_handle_;
    adc_cali_handle_t adc_cali_handle_;
    bool shtc3_ready_;
    bool adc_ready_;

    void shtc3_cmd(uint16_t cmd);
    bool shtc3_read(float& temp, float& humid);
    uint8_t shtc3_crc(uint8_t* data, size_t len);
};