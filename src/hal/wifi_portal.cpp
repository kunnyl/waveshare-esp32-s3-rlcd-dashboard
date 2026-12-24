#include "wifi_portal.h"
#include "wifi_portal_assets.h"
#include "wifi_portal_config.h"
#include "wifi_portal_pages.h"

#include <WiFi.h>
#include <esp_http_server.h>
#include <esp_heap_caps.h>
#include <esp_wifi.h>
#include <esp_err.h>

#include <cstdio>
#include <cstring>
#include <string>

DeviceConfig* WifiPortal::s_config = nullptr;
httpd_handle_t WifiPortal::s_server = nullptr;
String WifiPortal::s_apSSID;
std::atomic<int> WifiPortal::s_save_status(0);

namespace {

constexpr size_t kPostBufSize = 2048;

void set_html_headers(httpd_req_t* req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Connection", "close");
}

esp_err_t finish_chunked(httpd_req_t* req, esp_err_t err, const char* label) {
    if (err == ESP_OK) {
        err = httpd_resp_send_chunk(req, nullptr, 0);
    }
    if (err != ESP_OK) {
        Serial.printf("[Portal] %s response failed: %s\n", label, esp_err_to_name(err));
    }
    return err;
}

esp_err_t send_result_response(httpd_req_t* req, const DeviceConfig* cfg,
                               const char* title, const char* body, const char* state) {
    set_html_headers(req);
    esp_err_t err = portal_pages::sendResultPage(req, cfg, title, body, state);
    return finish_chunked(req, err, "result");
}

esp_err_t send_saving_response(httpd_req_t* req, const char* ssid) {
    set_html_headers(req);
    esp_err_t err = portal_pages::sendSavingPage(req, ssid);
    return finish_chunked(req, err, "saving");
}

} // namespace

esp_err_t WifiPortal::rootGetHandler(httpd_req_t* req) {
    set_html_headers(req);
    esp_err_t err = portal_pages::sendRootPage(req, s_config, s_apSSID.c_str());
    return finish_chunked(req, err, "GET /");
}

esp_err_t WifiPortal::styleCssGetHandler(httpd_req_t* req) {
    httpd_resp_set_type(req, "text/css; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_send(req, portal_assets::kCss, (ssize_t)portal_assets::kCssLen);
    if (err != ESP_OK) {
        Serial.printf("[Portal] GET /style.css failed: %s\n", esp_err_to_name(err));
    }
    return err;
}

esp_err_t WifiPortal::appJsGetHandler(httpd_req_t* req) {
    httpd_resp_set_type(req, "application/javascript; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_send(req, portal_assets::kJs, (ssize_t)portal_assets::kJsLen);
    if (err != ESP_OK) {
        Serial.printf("[Portal] GET /app.js failed: %s\n", esp_err_to_name(err));
    }
    return err;
}

esp_err_t WifiPortal::savePostHandler(httpd_req_t* req) {
    char* buf = (char*)heap_caps_malloc(kPostBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) {
        Serial.println("[Portal] POST /save: PSRAM allocation failed");
        return send_result_response(req, s_config, "操作失败", "设备内存不足，请重试。", "失败");
    }

    if (req->content_len >= kPostBufSize) {
        free(buf);
        return send_result_response(req, s_config, "提交内容过长", "请缩短后重试。", "失败");
    }

    size_t total = 0;
    int timeouts = 0;
    bool read_ok = true;
    while (total < req->content_len) {
        int ret = httpd_req_recv(req, buf + total, kPostBufSize - total - 1);
        if (ret == HTTPD_SOCK_ERR_TIMEOUT) {
            if (++timeouts > 2) {
                read_ok = false;
                break;
            }
            continue;
        }
        if (ret <= 0) {
            read_ok = false;
            break;
        }
        timeouts = 0;
        total += (size_t)ret;
    }

    if (!read_ok) {
        free(buf);
        Serial.printf("[Portal] POST /save: receive failed (%u/%u bytes)\n",
                      (unsigned)total, (unsigned)req->content_len);
        return send_result_response(req, s_config, "提交读取失败", "请返回配网页重试。", "失败");
    }

    buf[total] = '\0';
    std::string body(buf);
    free(buf);

    if (!s_config) {
        return send_result_response(req, nullptr, "配置不可用", "请重启设备后重试。", "失败");
    }

    portal_config::ApplyResult result = portal_config::apply(body, *s_config);
    if (!result.ok) {
        s_save_status.store(3);
        return send_result_response(req, s_config,
                                    result.errorTitle, result.errorBody, result.stateText);
    }

    s_save_status.store(1);
    esp_err_t err = send_saving_response(req, s_config->wifiSSID);

    // The configuration is already applied in memory. Finish the portal flow
    // even if the browser closed the connection before receiving the page.
    vTaskDelay(pdMS_TO_TICKS(500));
    s_save_status.store(2);
    return err;
}

esp_err_t WifiPortal::statusGetHandler(httpd_req_t* req) {
    int st = s_save_status.load();
    if (st == 2) {
        httpd_resp_set_status(req, "200 OK");
        // Keep status 2 observable until the portal task handles it; the main
        // loop must not lose the completion signal if the browser polls first.
        return httpd_resp_send(req, "", 0);
    }
    if (st == 3) {
        httpd_resp_set_status(req, "409 Conflict");
        s_save_status.store(0);
        return httpd_resp_send(req, "", 0);
    }
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, "", 0);
}

esp_err_t WifiPortal::captiveRedirectHandler(httpd_req_t* req) {
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, "", 0);
}

bool WifiPortal::start(DeviceConfig& cfg, const String& apSSID) {
    if (s_server) return true;
    s_config = &cfg;
    s_apSSID = apSSID;
    s_save_status.store(0);

    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(apSSID.c_str(), nullptr);
    esp_wifi_set_ps(WIFI_PS_NONE);
    Serial.printf("[Portal] AP+STA started: %s, IP: %s\n",
        apSSID.c_str(), WiFi.softAPIP().toString().c_str());

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.stack_size = 8192;
    config.max_req_hdr_len = 1024;
    config.lru_purge_enable = true;
    config.uri_match_fn = httpd_uri_match_wildcard;

    if (httpd_start(&s_server, &config) != ESP_OK) {
        Serial.println("[Portal] httpd start failed");
        s_server = nullptr;
        return false;
    }

    static const httpd_uri_t kRoutes[] = {
        { "/",          HTTP_GET,  rootGetHandler,     nullptr },
        { "/style.css", HTTP_GET,  styleCssGetHandler, nullptr },
        { "/app.js",    HTTP_GET,  appJsGetHandler,    nullptr },
        { "/save",      HTTP_POST, savePostHandler,    nullptr },
        { "/status",    HTTP_GET,  statusGetHandler,   nullptr },
        { "/*",         HTTP_GET,  captiveRedirectHandler, nullptr },
    };

    for (size_t i = 0; i < sizeof(kRoutes) / sizeof(kRoutes[0]); ++i) {
        esp_err_t err = httpd_register_uri_handler(s_server, &kRoutes[i]);
        if (err != ESP_OK) {
            Serial.printf("[Portal] route %s register failed: %s\n",
                          kRoutes[i].uri, esp_err_to_name(err));
            httpd_stop(s_server);
            s_server = nullptr;
            return false;
        }
    }

    Serial.println("[Portal] HTTP server started");
    return true;
}

bool WifiPortal::stop() {
    if (s_server) {
        httpd_stop(s_server);
        s_server = nullptr;
    }
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    delay(100);
    Serial.println("[Portal] stopped, AP off");
    return true;
}

bool WifiPortal::isActive() { return s_server != nullptr; }

int WifiPortal::status() { return s_save_status.load(); }
