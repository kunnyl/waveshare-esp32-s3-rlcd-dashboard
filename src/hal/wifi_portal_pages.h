#pragma once

#include <Arduino.h>
#include <esp_http_server.h>
#include "utils/config_store.h"

namespace portal_pages {

esp_err_t sendRootPage(httpd_req_t* req, const DeviceConfig* cfg, const char* apSsid);
esp_err_t sendResultPage(httpd_req_t* req, const DeviceConfig* cfg,
                         const char* title, const char* body, const char* stateText);
esp_err_t sendSavingPage(httpd_req_t* req, const char* ssid);

} // namespace portal_pages
