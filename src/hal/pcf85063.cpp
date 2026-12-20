#include "pcf85063.h"

namespace {
constexpr uint16_t kMinValidYear = 2024;
constexpr uint16_t kMaxValidYear = 2035;
constexpr uint32_t kRtcI2cSpeedHz = 300000;

constexpr uint8_t PCF85063_SEC_REG   = 0x04;
constexpr uint8_t PCF85063_CTRL1_REG = 0x00;
constexpr uint8_t PCF85063_RAM_REG   = 0x03;

bool isTmPlausible(const struct tm& local) {
    int year = local.tm_year + 1900;
    return year >= kMinValidYear && year <= kMaxValidYear;
}
}

Pcf85063::Pcf85063() : dev_(nullptr), ready_(false) {}

bool Pcf85063::begin(i2c_master_bus_handle_t bus) {
    if (!bus) return false;

    i2c_device_config_t cfg = {};
    cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    cfg.device_address = PCF85063_ADDR;
    cfg.scl_speed_hz = kRtcI2cSpeedHz;

    esp_err_t err = i2c_master_bus_add_device(bus, &cfg, &dev_);
    if (err != ESP_OK) {
        Serial.printf("[RTC] add device failed: %s\n", esp_err_to_name(err));
        return false;
    }

    uint8_t ram = 0;
    err = i2c_master_transmit_receive(dev_, &PCF85063_RAM_REG, 1, &ram, 1, -1);
    if (err != ESP_OK) {
        Serial.printf("[RTC] probe failed: %s\n", esp_err_to_name(err));
        i2c_master_bus_rm_device(dev_);
        dev_ = nullptr;
        return false;
    }

    uint8_t test = ram | 0x80;
    err = writeRegs(PCF85063_RAM_REG, &test, 1);
    if (!err) {
        uint8_t back = 0;
        readRegs(PCF85063_RAM_REG, &back, 1);
        if (!(back & 0x80)) {
            Serial.println("[RTC] RAM register not writable - wrong chip?");
            i2c_master_bus_rm_device(dev_);
            dev_ = nullptr;
            return false;
        }
        test = ram & ~0x80;
        writeRegs(PCF85063_RAM_REG, &test, 1);
    }

    uint8_t ctrl1 = 0;
    readRegs(PCF85063_CTRL1_REG, &ctrl1, 1);
    ctrl1 &= ~0x02;
    ctrl1 &= ~0x20;
    writeRegs(PCF85063_CTRL1_REG, &ctrl1, 1);

    ready_ = true;
    Serial.println("[RTC] PCF85063 detected and configured");
    return true;
}

bool Pcf85063::readRegs(uint8_t start, uint8_t* buf, size_t len) {
    if (!ready_) return false;
    esp_err_t err = i2c_master_transmit_receive(dev_, &start, 1, buf, len, -1);
    return (err == ESP_OK);
}

bool Pcf85063::writeRegs(uint8_t start, const uint8_t* buf, size_t len) {
    if (!ready_) return false;
    uint8_t tx[8];
    tx[0] = start;
    memcpy(tx + 1, buf, len);
    esp_err_t err = i2c_master_transmit(dev_, tx, len + 1, -1);
    return (err == ESP_OK);
}

bool Pcf85063::readRaw(RawTime& out) {
    uint8_t regs[7];
    if (!readRegs(PCF85063_SEC_REG, regs, 7)) {
        return false;
    }

    uint8_t sec_b = regs[0];
    if (sec_b & 0x80) {
        Serial.println("[RTC] OS flag set - oscillator stopped");
        return false;
    }

    out.second = bcdToDec(sec_b & 0x7F);
    out.minute = bcdToDec(regs[1] & 0x7F);
    out.hour   = bcdToDec(regs[2] & 0x3F);
    out.day    = bcdToDec(regs[3] & 0x3F);
    out.month  = bcdToDec(regs[5] & 0x1F);
    out.year   = bcdToDec(regs[6]) + 2000;
    return true;
}

bool Pcf85063::writeRaw(uint16_t year, uint8_t month, uint8_t day,
                        uint8_t hour, uint8_t minute, uint8_t second) {
    uint8_t regs[7];
    regs[0] = decToBcd(second) & 0x7F;
    regs[1] = decToBcd(minute);
    regs[2] = decToBcd(hour);
    regs[3] = decToBcd(day);
    regs[4] = 0;
    regs[5] = decToBcd(month);
    regs[6] = decToBcd(year % 100);
    return writeRegs(PCF85063_SEC_REG, regs, 7);
}

bool Pcf85063::restoreToSystem() {
    if (!ready_) return false;

    RawTime rtc;
    if (!readRaw(rtc)) {
        Serial.println("[RTC] read failed");
        return false;
    }

    if (rtc.year  < kMinValidYear || rtc.year  > kMaxValidYear ||
        rtc.month < 1 || rtc.month > 12 ||
        rtc.day   < 1 || rtc.day   > 31 ||
        rtc.hour  > 23 || rtc.minute > 59 || rtc.second > 59) {
        Serial.printf("[RTC] invalid fields: %04u-%02u-%02u %02u:%02u:%02u\n",
                      rtc.year, rtc.month, rtc.day,
                      rtc.hour, rtc.minute, rtc.second);
        return false;
    }

    struct tm tm = {};
    tm.tm_year = rtc.year - 1900;
    tm.tm_mon  = rtc.month - 1;
    tm.tm_mday = rtc.day;
    tm.tm_hour = rtc.hour;
    tm.tm_min  = rtc.minute;
    tm.tm_sec  = rtc.second;
    tm.tm_isdst = -1;

    time_t epoch = mktime(&tm);
    if (epoch == (time_t)-1) {
        Serial.println("[RTC] mktime failed");
        return false;
    }

    struct tm normalized = {};
    if (!localtime_r(&epoch, &normalized)) {
        Serial.println("[RTC] localtime_r failed");
        return false;
    }

    if (normalized.tm_year + 1900 != (int)rtc.year ||
        normalized.tm_mon  + 1    != (int)rtc.month ||
        normalized.tm_mday        != (int)rtc.day) {
        Serial.println("[RTC] normalized date mismatch - invalid date like Feb 30");
        return false;
    }

    struct timeval tv = { epoch, 0 };
    settimeofday(&tv, nullptr);

    Serial.printf("[RTC] restored: %04u-%02u-%02u %02u:%02u:%02u\n",
                  rtc.year, rtc.month, rtc.day,
                  rtc.hour, rtc.minute, rtc.second);
    return true;
}

bool Pcf85063::syncFromSystem() {
    if (!ready_) return false;

    time_t now = time(nullptr);
    if (now < 1700000000) {
        Serial.println("[RTC] system time not valid, skip sync");
        return false;
    }

    struct tm tm = {};
    if (!localtime_r(&now, &tm)) {
        Serial.println("[RTC] localtime_r failed, skip sync");
        return false;
    }

    if (!isTmPlausible(tm)) {
        Serial.println("[RTC] system time out of plausible range, skip sync");
        return false;
    }

    uint16_t year = tm.tm_year + 1900;
    if (!writeRaw(year, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec)) {
        Serial.println("[RTC] write failed");
        return false;
    }

    Serial.printf("[RTC] synced from system: %04u-%02u-%02u %02u:%02u:%02u\n",
                  year, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec);
    return true;
}