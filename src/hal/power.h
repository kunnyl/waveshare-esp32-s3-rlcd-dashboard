#pragma once

#include <Arduino.h>

class Power {
public:
    Power();
    void begin();
    void setUSBStatus(bool plugged);
    void enterLightSleep(uint32_t durationMs);
    bool isUSBPowered();

private:
    bool usbDetected_;
};