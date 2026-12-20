#pragma once

#include <Arduino.h>
#include <driver/i2c_master.h>
#include <sys/time.h>
#include <time.h>

#define PCF85063_ADDR 0x51

class Pcf85063 {
public:
    Pcf85063();
    bool begin(i2c_master_bus_handle_t bus);
    bool isReady() const { return ready_; }

    bool restoreToSystem();
    bool syncFromSystem();

private:
    i2c_master_dev_handle_t dev_;
    bool ready_;

    struct RawTime {
        uint16_t year;
        uint8_t  month;
        uint8_t  day;
        uint8_t  hour;
        uint8_t  minute;
        uint8_t  second;
    };

    bool readRaw(RawTime& out);
    bool writeRaw(uint16_t year, uint8_t month, uint8_t day,
                  uint8_t hour, uint8_t minute, uint8_t second);

    static uint8_t bcdToDec(uint8_t b) { return ((b >> 4) * 10) + (b & 0x0F); }
    static uint8_t decToBcd(uint8_t d) { return ((d / 10) << 4) | (d % 10); }

    bool readRegs(uint8_t start, uint8_t* buf, size_t len);
    bool writeRegs(uint8_t start, const uint8_t* buf, size_t len);
};