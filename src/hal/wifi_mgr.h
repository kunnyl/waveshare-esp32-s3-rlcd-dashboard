#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include "../utils/config_store.h"

class WifiMgr {
public:
    WifiMgr();

    void begin(DeviceConfig& cfg);
    bool connect(uint32_t timeoutMs = 15000);
    bool isConnected();
    int  getRSSI();
    void disconnect();

    String getPortalSSID();
    bool startConfigPortal();

private:
    DeviceConfig* config;
};