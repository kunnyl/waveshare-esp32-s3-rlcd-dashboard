#pragma once

#include <Arduino.h>
#include <esp_http_server.h>
#include <atomic>

#include "utils/config_store.h"

class WifiPortal {
public:
    static bool start(DeviceConfig& cfg, const String& apSSID);
    static bool stop();
    static bool isActive();
    static int  status();

private:
    static esp_err_t rootGetHandler(httpd_req_t* req);
    static esp_err_t styleCssGetHandler(httpd_req_t* req);
    static esp_err_t appJsGetHandler(httpd_req_t* req);
    static esp_err_t savePostHandler(httpd_req_t* req);
    static esp_err_t statusGetHandler(httpd_req_t* req);
    static esp_err_t captiveRedirectHandler(httpd_req_t* req);

    static DeviceConfig* s_config;
    static httpd_handle_t s_server;
    static String s_apSSID;
    static std::atomic<int> s_save_status;
};
