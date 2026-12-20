#include "sensor.h"
#include "utils/battery_soc.h"

Sensor::Sensor()
    : i2c_bus_(nullptr), i2c_dev_shtc3_(nullptr),
      adc1_handle_(nullptr), adc_cali_handle_(nullptr),
      shtc3_ready_(false), adc_ready_(false) {}

uint8_t Sensor::shtc3_crc(uint8_t* data, size_t len) {
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            if (crc & 0x80) crc = (crc << 1) ^ 0x131;
            else crc <<= 1;
        }
    }
    return crc;
}

void Sensor::shtc3_cmd(uint16_t cmd) {
    uint8_t buf[2] = {(uint8_t)(cmd >> 8), (uint8_t)(cmd & 0xFF)};
    i2c_master_transmit(i2c_dev_shtc3_, buf, 2, -1);
}

bool Sensor::shtc3_read(float& temp, float& humid) {
    shtc3_cmd(0x3517);
    vTaskDelay(pdMS_TO_TICKS(50));
    shtc3_cmd(0x7866);
    vTaskDelay(pdMS_TO_TICKS(20));

    uint8_t bytes[6];
    int ret = i2c_master_receive(i2c_dev_shtc3_, bytes, 6, -1);
    if (ret != ESP_OK) return false;
    if (shtc3_crc(bytes, 2) != bytes[2]) return false;
    if (shtc3_crc(bytes + 3, 2) != bytes[5]) return false;

    uint16_t tRaw = (bytes[0] << 8) | bytes[1];
    uint16_t hRaw = (bytes[3] << 8) | bytes[4];

    temp = 175.0f * (float)tRaw / 65536.0f - 45.0f - 4.0f;
    humid = 100.0f * (float)hRaw / 65536.0f;

    shtc3_cmd(0xB098);
    return true;
}

void Sensor::begin() {
    i2c_master_bus_config_t bus_cfg = {};
    bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_cfg.scl_io_num = (gpio_num_t)SENSOR_I2C_SCL;
    bus_cfg.sda_io_num = (gpio_num_t)SENSOR_I2C_SDA;
    bus_cfg.glitch_ignore_cnt = 7;
    bus_cfg.flags.enable_internal_pullup = true;

    if (i2c_new_master_bus(&bus_cfg, &i2c_bus_) != ESP_OK) {
        Serial.println("[Sensor] I2C bus init failed");
        return;
    }

    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = SHTC3_ADDR;
    dev_cfg.scl_speed_hz = 400000;

    if (i2c_master_bus_add_device(i2c_bus_, &dev_cfg, &i2c_dev_shtc3_) != ESP_OK) {
        Serial.println("[Sensor] SHTC3 device add failed");
        return;
    }

    shtc3_cmd(0x3517);
    vTaskDelay(pdMS_TO_TICKS(50));
    shtc3_cmd(0x805D);
    vTaskDelay(pdMS_TO_TICKS(20));

    float t = 0, h = 0;
    if (shtc3_read(t, h)) {
        shtc3_ready_ = true;
        Serial.printf("[Sensor] SHTC3 OK T=%.1fC H=%.1f%%\n", t, h);
    } else {
        Serial.println("[Sensor] SHTC3 NACK - check wiring");
    }

    adc_oneshot_unit_init_cfg_t adc_cfg = {};
    adc_cfg.unit_id = ADC_UNIT_1;
    adc_oneshot_new_unit(&adc_cfg, &adc1_handle_);

    adc_oneshot_chan_cfg_t ch_cfg = {};
    ch_cfg.bitwidth = ADC_BITWIDTH_12;
    ch_cfg.atten = ADC_ATTEN_DB_12;
    adc_oneshot_config_channel(adc1_handle_, BATTERY_ADC_CHAN, &ch_cfg);

    adc_cali_curve_fitting_config_t cali_cfg = {};
    cali_cfg.unit_id = ADC_UNIT_1;
    cali_cfg.atten = ADC_ATTEN_DB_12;
    cali_cfg.bitwidth = ADC_BITWIDTH_12;
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &adc_cali_handle_) == ESP_OK) {
        adc_ready_ = true;
        float v = readBatteryVoltage();
        uint8_t lvl = readBatteryLevel();
        Serial.printf("[Sensor] ADC OK batt=%.2fV level=%d%%\n", v, lvl);
    } else {
        Serial.println("[Sensor] ADC cali failed");
    }
}

bool Sensor::readTempHumid(float& temp, float& humid) {
    if (!shtc3_ready_) {
        temp = 24.0f;
        humid = 50.0f;
        return false;
    }
    return shtc3_read(temp, humid);
}

float Sensor::readBatteryVoltage() {
    if (!adc_ready_ || !adc1_handle_) {
        return 3.7f;
    }
    int raw = 0, cali_mv = 0;
    adc_oneshot_read(adc1_handle_, BATTERY_ADC_CHAN, &raw);
    adc_cali_raw_to_voltage(adc_cali_handle_, raw, &cali_mv);
    return 0.001f * cali_mv * 3.0f;
}

uint8_t Sensor::readBatteryLevel() {
    static BatterySocTracker tracker;
    float v = readBatteryVoltage();
    bool charging = (v > 4.02f);
    return (uint8_t)battery_display_soc(&tracker, v, charging);
}