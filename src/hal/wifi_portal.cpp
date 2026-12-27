#include "wifi_portal.h"
#include "wifi_portal_assets.h"
#include "utils/config_store.h"

#include <WiFi.h>
#include <esp_http_server.h>
#include <esp_wifi.h>
#include <esp_log.h>
#include <cstring>
#include <cstdio>
#include <string>
#include <cstdlib>

DeviceConfig* WifiPortal::s_config = nullptr;
httpd_handle_t WifiPortal::s_server = nullptr;
String WifiPortal::s_apSSID;
int WifiPortal::s_save_status = 0;

namespace {

constexpr size_t kHtmlBufSize = 32768;
constexpr size_t kPostBufSize = 4096;
constexpr size_t kMaxApCount = 32;

void html_append(char* html, size_t html_len, const char* fmt, ...) {
    size_t used = strnlen(html, html_len);
    if (used >= html_len - 1) { html[html_len - 1] = '\0'; return; }
    size_t remaining = html_len - used;
    va_list args;
    va_start(args, fmt);
    int written = vsnprintf(html + used, remaining, fmt, args);
    va_end(args);
    if (written < 0) { html[used] = '\0'; }
    else if ((size_t)written >= remaining) { html[html_len - 1] = '\0'; }
}

std::string url_decode(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '+') { out += ' '; }
        else if (in[i] == '%' && i + 2 < in.size()) {
            int val = 0;
            sscanf(in.substr(i + 1, 2).c_str(), "%2x", &val);
            out += (char)val;
            i += 2;
        } else {
            out += in[i];
        }
    }
    return out;
}

std::string html_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out += c;
        }
    }
    return out;
}

std::string get_form_value(const std::string& body, const std::string& key) {
    size_t pos = body.find(key + "=");
    if (pos == std::string::npos) return "";
    pos += key.size() + 1;
    size_t end = body.find('&', pos);
    if (end == std::string::npos) end = body.size();
    return url_decode(body.substr(pos, end - pos));
}

std::string normalize_pve_host(std::string host) {
    auto is_space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!host.empty() && is_space(host.front())) host.erase(host.begin());
    while (!host.empty() && is_space(host.back())) host.pop_back();
    if (host.rfind("https://", 0) == 0) host.erase(0, 8);
    else if (host.rfind("http://", 0) == 0) host.erase(0, 7);
    while (!host.empty() && host.back() == '/') host.pop_back();
    return host;
}

bool parse_port_value(const std::string& text, int default_port, int* out) {
    if (text.empty()) {
        *out = default_port;
        return true;
    }
    char* end = nullptr;
    long value = strtol(text.c_str(), &end, 10);
    if (!end || *end != '\0' || value <= 0 || value > 65535) return false;
    *out = static_cast<int>(value);
    return true;
}

void append_wifi_scan_list(char* html, size_t html_len) {
    html_append(html, html_len,
        "<section class='wifi-section portal-panel'><div class='portal-panel-body'>"
        "<div class='section-title'><span>附近的 Wi-Fi（点击填入）</span></div>"
        "<div class='wifi-list'>");

    wifi_scan_config_t scan_config = {};
    esp_err_t err = esp_wifi_scan_start(&scan_config, true);
    if (err != ESP_OK) {
        html_append(html, html_len, "<p class='muted'>Wi-Fi 正在扫描，请稍后刷新页面。</p>");
    } else {
        uint16_t ap_count = 0;
        esp_wifi_scan_get_ap_num(&ap_count);
        if (ap_count > kMaxApCount) ap_count = kMaxApCount;
        if (ap_count == 0) {
            html_append(html, html_len, "<p class='muted'>没有发现可用的 Wi-Fi 网络。</p>");
        } else {
            wifi_ap_record_t* records = (wifi_ap_record_t*)heap_caps_malloc(
                ap_count * sizeof(wifi_ap_record_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (records) {
                uint16_t record_count = ap_count;
                esp_wifi_scan_get_ap_records(&record_count, records);
                for (uint16_t i = 0; i < record_count; ++i) {
                    if (records[i].ssid[0] == '\0') continue;
                    std::string ssid((char*)records[i].ssid, strnlen((char*)records[i].ssid, 32));
                    std::string safe = html_escape(ssid);
                    html_append(html, html_len,
                        "<button type='button' class='wifi' data-ssid=\"%s\" onclick=\"pick(this.dataset.ssid)\">"
                        "<span>%s</span><b>%d dBm</b></button>",
                        safe.c_str(), safe.c_str(), records[i].rssi);
                }
                free(records);
            }
        }
    }
    html_append(html, html_len, "</div></div></section>");
}

esp_err_t root_get_handler(httpd_req_t* req) {
    char* html = (char*)heap_caps_malloc(kHtmlBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!html) return ESP_FAIL;
    memset(html, 0, kHtmlBufSize);

    std::string safe_ssid = WifiPortal::s_config ? html_escape(WifiPortal::s_config->wifiSSID) : "";
    std::string safe_qw_key = WifiPortal::s_config ? html_escape(WifiPortal::s_config->qweatherKey) : "";
    std::string safe_qw_host = WifiPortal::s_config ? html_escape(WifiPortal::s_config->qweatherHost) : "";
    std::string safe_city = WifiPortal::s_config ? html_escape(WifiPortal::s_config->location) : "";
    std::string safe_alm = WifiPortal::s_config ? html_escape(WifiPortal::s_config->almanacKey) : "";
    std::string safe_ap = html_escape(WifiPortal::s_apSSID.c_str());

    std::string safe_syno_host = WifiPortal::s_config ? html_escape(WifiPortal::s_config->synoHost) : "";
    char syno_port_buf[16] = "";
    char syno_dkport_buf[16] = "";
    const char* syno_https_checked = "";
    if (WifiPortal::s_config) {
        if (WifiPortal::s_config->synoPort > 0) snprintf(syno_port_buf, sizeof(syno_port_buf), "%d", WifiPortal::s_config->synoPort);
        if (WifiPortal::s_config->synoDockerPort > 0) snprintf(syno_dkport_buf, sizeof(syno_dkport_buf), "%d", WifiPortal::s_config->synoDockerPort);
        if (WifiPortal::s_config->synoUseHTTPS) syno_https_checked = "checked";
    }
    std::string safe_syno_user = WifiPortal::s_config ? html_escape(WifiPortal::s_config->synoUser) : "";

    std::string safe_pve_host = WifiPortal::s_config ? html_escape(WifiPortal::s_config->pveHost) : "";
    char pve_port_buf[16] = "8006";
    const char* pve_tls_checked = "";
    std::string safe_pve_token_id = WifiPortal::s_config ? html_escape(WifiPortal::s_config->pveTokenId) : "";
    if (WifiPortal::s_config) {
        if (WifiPortal::s_config->pvePort > 0) {
            snprintf(pve_port_buf, sizeof(pve_port_buf), "%u",
                     static_cast<unsigned>(WifiPortal::s_config->pvePort));
        }
        if (WifiPortal::s_config->pveTlsVerify) pve_tls_checked = "checked";
    }

    html_append(html, kHtmlBufSize,
        "<!doctype html><html lang='zh-CN'><head><meta charset='utf-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>RLCD Dashboard 配网</title>"
        "<style>%s</style><script>%s</script></head>"
        "<body><main class='portal-shell'>"
        "<header class='portal-header'><div class='brand-lockup'>"
        "<div class='brand-mark'>RL</div>"
        "<div class='brand-copy'><h1>RLCD Dashboard</h1>"
        "<p>网络、天气与应用设置</p></div></div>"
        "<div class='ap-meta'><span>设备热点</span><strong>%s</strong></div></header>",
        portal_ui::kCommonCss, portal_ui::kCommonScript,
        safe_ap.c_str());
    html_append(html, kHtmlBufSize, "<section class='portal-form-shell'>");
    html_append(html, kHtmlBufSize,
        portal_ui::kFormHtml,
        safe_ssid.c_str(), safe_qw_key.c_str(), safe_qw_host.c_str(),
        safe_city.c_str(),
        safe_syno_host.c_str(), syno_port_buf, safe_syno_user.c_str(),
        syno_https_checked, syno_dkport_buf,
        safe_pve_host.c_str(), pve_port_buf, safe_pve_token_id.c_str(),
        pve_tls_checked,
        safe_alm.c_str());
    if (WifiPortal::s_config && strcmp(WifiPortal::s_config->weatherSource, "open_meteo") == 0) {
        html_append(html, kHtmlBufSize,
            "<script>document.getElementById('open-meteo').checked=true;selectWeatherProvider();</script>");
    }

    html_append(html, kHtmlBufSize, "</section>");
    append_wifi_scan_list(html, kHtmlBufSize);
    html_append(html, kHtmlBufSize, "</main></body></html>");

    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Connection", "close");
    esp_err_t err = httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
    free(html);
    return err;
}

esp_err_t send_result_page(httpd_req_t* req, const char* title, const char* body, const char* state_text) {
    char* html = (char*)heap_caps_malloc(kHtmlBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!html) return ESP_FAIL;
    memset(html, 0, kHtmlBufSize);

    std::string safe_title = html_escape(title);
    std::string safe_body = html_escape(body);
    std::string safe_state = html_escape(state_text);
    std::string safe_ssid = WifiPortal::s_config ? html_escape(WifiPortal::s_config->wifiSSID) : "";

    html_append(html, kHtmlBufSize,
        "<!doctype html><html lang='zh-CN'><head><meta charset='utf-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>配网结果</title><style>%s</style></head>"
        "<body><main class='result-shell'><section class='portal-panel result-panel'>"
        "<div class='result-state'>%s</div><h1>%s</h1><p>%s</p>"
        "<div class='meta'>Wi-Fi：%s<br>天气城市：%s</div>"
        "<a class='primary-link' href='/'>返回配网页</a></section></main></body></html>",
        portal_ui::kCommonCss,
        safe_state.c_str(), safe_title.c_str(), safe_body.c_str(),
        safe_ssid.c_str(),
        WifiPortal::s_config ? html_escape(WifiPortal::s_config->location).c_str() : "");

    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
    free(html);
    return err;
}

esp_err_t save_post_handler(httpd_req_t* req) {
    char* buf = (char*)heap_caps_malloc(kPostBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) return ESP_FAIL;
    memset(buf, 0, kPostBufSize);

    if (req->content_len >= kPostBufSize) {
        free(buf);
        return send_result_page(req, "提交内容过长", "请缩短后重试。", "失败");
    }

    int total = 0;
    while (total < (int)req->content_len) {
        int ret = httpd_req_recv(req, buf + total, kPostBufSize - total - 1);
        if (ret <= 0) break;
        total += ret;
    }
    buf[total] = '\0';

    std::string body(buf);
    free(buf);

    std::string ssid = get_form_value(body, "ssid");
    std::string pass = get_form_value(body, "pass");
    std::string wprov = get_form_value(body, "weather_provider");
    std::string api_key = get_form_value(body, "api_key");
    std::string api_host = get_form_value(body, "api_host");
    std::string city = get_form_value(body, "weather_city");
    std::string alm_key = get_form_value(body, "alm_key");

    std::string syno_host = get_form_value(body, "syno_host");
    std::string syno_port_s = get_form_value(body, "syno_port");
    std::string syno_user = get_form_value(body, "syno_user");
    std::string syno_pass = get_form_value(body, "syno_pass");
    std::string syno_https_s = get_form_value(body, "syno_https");
    std::string syno_dkport_s = get_form_value(body, "syno_dkport");

    std::string pve_host = get_form_value(body, "pve_host");
    std::string pve_port_s = get_form_value(body, "pve_port");
    std::string pve_token_id = get_form_value(body, "pve_token_id");
    std::string pve_token_secret = get_form_value(body, "pve_token_secret");
    std::string pve_tls_verify_s = get_form_value(body, "pve_tls_verify");

    if (ssid.empty()) {
        WifiPortal::s_save_status = 3;
        return send_result_page(req, "配置信息不完整",
            "请至少填写 Wi-Fi 名称。", "提示");
    }

    pve_host = normalize_pve_host(pve_host);
    int pve_port = 8006;
    if (!parse_port_value(pve_port_s, 8006, &pve_port)) {
        WifiPortal::s_save_status = 3;
        return send_result_page(req, "PVE 配置无效",
            "PVE 端口必须是 1-65535 之间的数字。", "提示");
    }
    if (pve_host.size() >= sizeof(WifiPortal::s_config->pveHost) ||
        pve_token_id.size() >= sizeof(WifiPortal::s_config->pveTokenId) ||
        (!pve_token_secret.empty() && pve_token_secret.size() >= sizeof(WifiPortal::s_config->pveTokenSecret))) {
        WifiPortal::s_save_status = 3;
        return send_result_page(req, "PVE 配置过长",
            "PVE 地址、Token ID 或 Token Secret 超出长度限制。", "提示");
    }

    if (WifiPortal::s_config) {
        strncpy(WifiPortal::s_config->wifiSSID, ssid.c_str(), sizeof(WifiPortal::s_config->wifiSSID) - 1);
        WifiPortal::s_config->wifiSSID[sizeof(WifiPortal::s_config->wifiSSID) - 1] = '\0';
        if (!pass.empty()) {
            strncpy(WifiPortal::s_config->wifiPassword, pass.c_str(), sizeof(WifiPortal::s_config->wifiPassword) - 1);
            WifiPortal::s_config->wifiPassword[sizeof(WifiPortal::s_config->wifiPassword) - 1] = '\0';
        }
        strncpy(WifiPortal::s_config->weatherSource,
            wprov.empty() ? "qweather" : wprov.c_str(),
            sizeof(WifiPortal::s_config->weatherSource) - 1);
        WifiPortal::s_config->weatherSource[sizeof(WifiPortal::s_config->weatherSource) - 1] = '\0';
        strncpy(WifiPortal::s_config->qweatherKey, api_key.c_str(), sizeof(WifiPortal::s_config->qweatherKey) - 1);
        WifiPortal::s_config->qweatherKey[sizeof(WifiPortal::s_config->qweatherKey) - 1] = '\0';
        strncpy(WifiPortal::s_config->qweatherHost, api_host.c_str(), sizeof(WifiPortal::s_config->qweatherHost) - 1);
        WifiPortal::s_config->qweatherHost[sizeof(WifiPortal::s_config->qweatherHost) - 1] = '\0';
        strncpy(WifiPortal::s_config->location, city.c_str(), sizeof(WifiPortal::s_config->location) - 1);
        WifiPortal::s_config->location[sizeof(WifiPortal::s_config->location) - 1] = '\0';
        strncpy(WifiPortal::s_config->almanacKey, alm_key.c_str(), sizeof(WifiPortal::s_config->almanacKey) - 1);
        WifiPortal::s_config->almanacKey[sizeof(WifiPortal::s_config->almanacKey) - 1] = '\0';

        strncpy(WifiPortal::s_config->synoHost, syno_host.c_str(), sizeof(WifiPortal::s_config->synoHost) - 1);
        WifiPortal::s_config->synoHost[sizeof(WifiPortal::s_config->synoHost) - 1] = '\0';
        if (!syno_port_s.empty()) {
            WifiPortal::s_config->synoPort = atoi(syno_port_s.c_str());
            if (WifiPortal::s_config->synoPort <= 0) WifiPortal::s_config->synoPort = 5000;
        }
        strncpy(WifiPortal::s_config->synoUser, syno_user.c_str(), sizeof(WifiPortal::s_config->synoUser) - 1);
        WifiPortal::s_config->synoUser[sizeof(WifiPortal::s_config->synoUser) - 1] = '\0';
        if (!syno_pass.empty()) {
            strncpy(WifiPortal::s_config->synoPasswd, syno_pass.c_str(), sizeof(WifiPortal::s_config->synoPasswd) - 1);
            WifiPortal::s_config->synoPasswd[sizeof(WifiPortal::s_config->synoPasswd) - 1] = '\0';
        }
        WifiPortal::s_config->synoUseHTTPS = (syno_https_s == "1");
        if (!syno_dkport_s.empty()) {
            WifiPortal::s_config->synoDockerPort = atoi(syno_dkport_s.c_str());
            if (WifiPortal::s_config->synoDockerPort < 0) WifiPortal::s_config->synoDockerPort = 0;
        } else {
            WifiPortal::s_config->synoDockerPort = 0;
        }

        strncpy(WifiPortal::s_config->pveHost, pve_host.c_str(), sizeof(WifiPortal::s_config->pveHost) - 1);
        WifiPortal::s_config->pveHost[sizeof(WifiPortal::s_config->pveHost) - 1] = '\0';
        WifiPortal::s_config->pvePort = static_cast<uint16_t>(pve_port);
        strncpy(WifiPortal::s_config->pveTokenId, pve_token_id.c_str(), sizeof(WifiPortal::s_config->pveTokenId) - 1);
        WifiPortal::s_config->pveTokenId[sizeof(WifiPortal::s_config->pveTokenId) - 1] = '\0';
        if (!pve_token_secret.empty()) {
            strncpy(WifiPortal::s_config->pveTokenSecret, pve_token_secret.c_str(),
                    sizeof(WifiPortal::s_config->pveTokenSecret) - 1);
            WifiPortal::s_config->pveTokenSecret[sizeof(WifiPortal::s_config->pveTokenSecret) - 1] = '\0';
        }
        WifiPortal::s_config->pveTlsVerify = (pve_tls_verify_s == "1");
    }

    WifiPortal::s_save_status = 1;

    char poll_script[] = "<script>"
        "function poll(){fetch('/status',{cache:'no-store'}).then(function(r){"
        "if(r.status===200){return;}"
        "if(r.status===409){location.replace('/');return;}"
        "setTimeout(poll,1000);"
        "}).catch(function(){setTimeout(poll,1200);});}"
        "setTimeout(poll,800);"
        "</script>";

    char* html = (char*)heap_caps_malloc(kHtmlBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!html) return ESP_FAIL;
    memset(html, 0, kHtmlBufSize);

    std::string safe_ssid = html_escape(ssid);
    html_append(html, kHtmlBufSize,
        "<!doctype html><html lang='zh-CN'><head><meta charset='utf-8'>"
        "<title>正在保存</title><style>%s</style></head>"
        "<body><main class='result-shell'><section class='portal-panel result-panel'>"
        "<div class='result-state'>验证中</div>"
        "<h1>正在验证网络配置</h1>"
        "<p>设备正在连接 Wi-Fi 并验证设置，请稍候…</p>"
        "<div class='meta'>Wi-Fi：%s</div>"
        "<a class='primary-link' href='/'>返回配网页</a>"
        "%s</section></main></body></html>",
        portal_ui::kCommonCss, safe_ssid.c_str(), poll_script);

    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
    free(html);

    if (err == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(500));
        WifiPortal::s_save_status = 2;
    }
    return err;
}

esp_err_t status_get_handler(httpd_req_t* req) {
    if (WifiPortal::s_save_status == 2) {
        httpd_resp_set_status(req, "200 OK");
        WifiPortal::s_save_status = 0;
        return httpd_resp_send(req, "", 0);
    } else if (WifiPortal::s_save_status == 3) {
        httpd_resp_set_status(req, "409 Conflict");
        WifiPortal::s_save_status = 0;
        return httpd_resp_send(req, "", 0);
    }
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, "", 0);
}

esp_err_t captive_redirect_handler(httpd_req_t* req) {
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, "", 0);
}

const httpd_uri_t kRootRoute   = { "/",           HTTP_GET,  root_get_handler,     nullptr };
const httpd_uri_t kSaveRoute   = { "/save",       HTTP_POST, save_post_handler,    nullptr };
const httpd_uri_t kStatusRoute = { "/status",     HTTP_GET,  status_get_handler,   nullptr };
const httpd_uri_t kWildRoute   = { "/*",          HTTP_GET,  captive_redirect_handler, nullptr };

} // namespace

bool WifiPortal::start(DeviceConfig& cfg, const String& apSSID) {
    if (s_server) return true;
    s_config = &cfg;
    s_apSSID = apSSID;
    s_save_status = 0;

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
        return false;
    }

    httpd_register_uri_handler(s_server, &kRootRoute);
    httpd_register_uri_handler(s_server, &kSaveRoute);
    httpd_register_uri_handler(s_server, &kStatusRoute);
    httpd_register_uri_handler(s_server, &kWildRoute);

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

int WifiPortal::status() { return s_save_status; }
