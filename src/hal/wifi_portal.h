#pragma once

#include <Arduino.h>
#include <esp_http_server.h>
#include "utils/config_store.h"

class WifiPortal {
public:
    static bool start(DeviceConfig& cfg, const String& apSSID);
    static bool stop();
    static bool isActive();
    static int  status();

    static DeviceConfig* s_config;
    static httpd_handle_t s_server;
    static String s_apSSID;
    static int s_save_status;
};