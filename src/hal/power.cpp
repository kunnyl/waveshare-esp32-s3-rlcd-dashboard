#include "power.h"
#include <esp_sleep.h>

Power::Power() : usbDetected_(false) {}

void Power::begin() {
    esp_sleep_enable_timer_wakeup(0);
}

void Power::setUSBStatus(bool plugged) {
    usbDetected_ = plugged;
}

bool Power::isUSBPowered() {
    return usbDetected_;
}

void Power::enterLightSleep(uint32_t durationMs) {
    if (durationMs == 0) return;
    esp_err_t err = esp_sleep_enable_timer_wakeup(durationMs * 1000ULL);
    if (err != ESP_OK) return;
    esp_light_sleep_start();
}