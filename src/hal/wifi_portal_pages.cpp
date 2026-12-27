#include "wifi_portal_pages.h"

#include <esp_err.h>
#include <esp_heap_caps.h>
#include <esp_wifi.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

constexpr size_t kChunkBufSize = 256;
constexpr size_t kMaxApCount = 32;

class ChunkWriter {
public:
    explicit ChunkWriter(httpd_req_t* req) : req_(req) {}

    esp_err_t error() const { return err_; }

    esp_err_t flush() {
        if (err_ == ESP_OK && used_ > 0) {
            esp_err_t err = httpd_resp_send_chunk(req_, buf_, (ssize_t)used_);
            used_ = 0;
            if (err != ESP_OK) err_ = err;
        }
        return err_;
    }

    void text(const char* s) {
        if (s) append(s, strlen(s));
    }

    template <size_t N>
    void literal(const char (&s)[N]) {
        append(s, N - 1);
    }

    void escaped(const char* s) {
        if (s) escaped(s, strlen(s));
    }

    void escaped(const char* s, size_t len) {
        if (err_ != ESP_OK || !s) return;
        for (size_t i = 0; i < len && s[i] != '\0'; ++i) {
            const char* rep = nullptr;
            switch (s[i]) {
                case '&': rep = "&amp;"; break;
                case '<': rep = "&lt;"; break;
                case '>': rep = "&gt;"; break;
                case '"': rep = "&quot;"; break;
                case '\'': rep = "&#39;"; break;
                default: break;
            }
            if (rep) append(rep, strlen(rep));
            else append(s + i, 1);
            if (err_ != ESP_OK) return;
        }
    }

    void number(int value) {
        if (err_ != ESP_OK) return;
        char buf[16];
        int n = snprintf(buf, sizeof(buf), "%d", value);
        if (n <= 0 || n >= (int)sizeof(buf)) {
            err_ = ESP_ERR_INVALID_SIZE;
            return;
        }
        append(buf, (size_t)n);
    }

private:
    void append(const char* data, size_t len) {
        while (len > 0 && err_ == ESP_OK) {
            if (used_ == kChunkBufSize) {
                flush();
                if (err_ != ESP_OK) return;
            }
            size_t space = kChunkBufSize - used_;
            size_t copy = len < space ? len : space;
            memcpy(buf_ + used_, data, copy);
            used_ += copy;
            data += copy;
            len -= copy;
        }
    }

    httpd_req_t* req_;
    char buf_[kChunkBufSize];
    size_t used_ = 0;
    esp_err_t err_ = ESP_OK;
};

void sendHead(ChunkWriter& w, const char* title) {
    w.literal("<!doctype html><html lang='zh-CN'><head><meta charset='utf-8'>"
              "<meta name='viewport' content='width=device-width,initial-scale=1'>"
              "<title>");
    w.escaped(title);
    w.literal("</title><link rel='stylesheet' href='/style.css'>"
              "<script src='/app.js' defer></script></head>");
}

void sendNetworkSection(ChunkWriter& w, const DeviceConfig* cfg) {
    w.literal(
        "<section class='portal-form-shell'>"
        "<form method='post' action='/save' accept-charset='UTF-8' onsubmit='return beginSave(this)'>"
        "  <div class='form-section section-network'>"
        "    <div class='section-heading'>"
        "      <span class='section-index'>01</span>"
        "      <div><h2>联网配置</h2><p>连接并验证后自动进入工作状态</p></div>"
        "    </div>"
        "    <div class='field'>"
        "      <label for='wifi-ssid'>Wi-Fi 名称（SSID）</label>"
        "      <input id='wifi-ssid' name='ssid' placeholder='请选择或输入 Wi-Fi 名称' value='");
    w.escaped(cfg ? cfg->wifiSSID : "");
    w.literal(
        "' autocomplete='off'>"
        "    </div>"
        "    <div class='field'>"
        "      <label for='wifi-pass'>Wi-Fi 密码</label>"
        "      <input id='wifi-pass' name='pass' placeholder='请输入 Wi-Fi 密码' type='password' autocomplete='current-password'>"
        "      <p class='hint'>SSID 未改变时，密码留空可继续使用原密码。</p>"
        "    </div>"
        "  </div>");
}

void sendWeatherSection(ChunkWriter& w, const DeviceConfig* cfg) {
    const bool openMeteo = cfg && strcmp(cfg->weatherSource, "open_meteo") == 0;
    w.literal(
        "  <div class='form-section section-weather'>"
        "    <div class='section-heading'>"
        "      <span class='section-index'>02</span>"
        "      <div><h2>天气服务</h2><p>用于天气、预报与空气质量</p></div>"
        "    </div>"
        "    <div class='field'>"
        "      <label style='display:flex;align-items:center;gap:8px'><input id='open-meteo' type='checkbox' onchange='selectWeatherProvider()'");
    if (openMeteo) w.literal(" checked");
    w.literal(
        " style='width:18px;height:18px;padding:0;margin:0'> 使用 Open-Meteo</label>"
        "      <input id='weather-provider' type='hidden' name='weather_provider' value='qweather'>"
        "      <p class='hint'>开启后无需和风密钥，不提供天气预警，空气质量使用 US AQI。</p>"
        "    </div>"
        "    <div class='field' data-qweather>"
        "      <label for='weather-key'>和风天气 API 密钥</label>"
        "      <input id='weather-key' name='api_key' placeholder='请输入和风天气 API Key' value='");
    w.escaped(cfg ? cfg->qweatherKey : "");
    w.literal(
        "' autocomplete='off'>"
        "    </div>"
        "    <div class='field' data-qweather>"
        "      <label for='weather-host'>和风天气 API Host</label>"
        "      <input id='weather-host' name='api_host' placeholder='例如：abc123.re.qweatherapi.com' value='");
    w.escaped(cfg ? cfg->qweatherHost : "");
    w.literal(
        "' autocomplete='off'>"
        "      <p class='hint'>请在和风天气控制台\"设置 → API Host\"中查看；只填写域名，不含 https:// 和路径。</p>"
        "    </div>"
        "    <div class='field'>"
        "      <label for='weather-city'>天气城市 <em>选填</em></label>"
        "      <input id='weather-city' name='weather_city' placeholder='中文城市名，如：南京、杭州' value='");
    w.escaped(cfg ? cfg->location : "");
    w.literal(
        "' autocomplete='off'>"
        "      <p class='hint'>保存后设备会自动查询经纬度和城市 ID。</p>"
        "    </div>"
        "  </div>");
}

void sendSynologySection(ChunkWriter& w, const DeviceConfig* cfg) {
    w.literal(
        "  <div class='form-section section-syno'>"
        "    <div class='section-heading'>"
        "      <span class='section-index'>03</span>"
        "      <div><h2>群晖 NAS <em>选填</em></h2><p>启用群晖监控页，需 DSM 账号</p></div>"
        "    </div>"
        "    <div class='field'>"
        "      <label for='syno-host'>DSM 地址</label>"
        "      <input id='syno-host' name='syno_host' placeholder='例如：192.168.1.100' value='");
    w.escaped(cfg ? cfg->synoHost : "");
    w.literal(
        "' autocomplete='off'>"
        "    </div>"
        "    <div class='field'>"
        "      <label for='syno-port'>DSM 端口</label>"
        "      <input id='syno-port' name='syno_port' placeholder='默认 5000' value='");
    if (cfg && cfg->synoPort > 0) w.number(cfg->synoPort);
    w.literal(
        "' autocomplete='off'>"
        "    </div>"
        "    <div class='field'>"
        "      <label for='syno-user'>DSM 用户名</label>"
        "      <input id='syno-user' name='syno_user' placeholder='例如：your_account' value='");
    w.escaped(cfg ? cfg->synoUser : "");
    w.literal(
        "' autocomplete='off'>"
        "      <p class='hint'>建议使用只读权限的监控账号。</p>"
        "    </div>"
        "    <div class='field'>"
        "      <label for='syno-pass'>DSM 密码</label>"
        "      <input id='syno-pass' name='syno_pass' placeholder='请输入密码' type='password' autocomplete='current-password'>"
        "    </div>"
        "    <div class='field'>"
        "      <label style='display:flex;align-items:center;gap:8px'><input id='syno-https' type='checkbox' name='syno_https' value='1'");
    if (cfg && cfg->synoUseHTTPS) w.literal(" checked");
    w.literal(
        " style='width:18px;height:18px;padding:0;margin:0'> DSM 使用 HTTPS</label>"
        "    </div>"
        "    <div class='field'>"
        "      <label for='syno-dkport'>docker-socket-proxy 端口 <em>选填</em></label>"
        "      <input id='syno-dkport' name='syno_dkport' placeholder='例如：2375；留空跳过容器监控' value='");
    if (cfg && cfg->synoDockerPort > 0) w.number(cfg->synoDockerPort);
    w.literal(
        "' autocomplete='off'>"
        "      <p class='hint'>需群晖侧部署 docker-socket-proxy 容器暴露 TCP 端口。</p>"
        "    </div>"
        "  </div>");
}

void sendPveSection(ChunkWriter& w, const DeviceConfig* cfg) {
    w.literal(
        "  <div class='form-section section-pve'>"
        "    <div class='section-heading'>"
        "      <span class='section-index'>04</span>"
        "      <div><h2>PVE 虚拟化 <em>选填</em></h2><p>启用 PVE 监控页，需 API Token</p></div>"
        "    </div>"
        "    <div class='field'>"
        "      <label for='pve-host'>PVE 地址</label>"
        "      <input id='pve-host' name='pve_host' placeholder='例如：192.168.1.5' value='");
    w.escaped(cfg ? cfg->pveHost : "");
    w.literal(
        "' autocomplete='off'>"
        "      <p class='hint'>只填写 IP 或域名，不含 https://；设备始终使用 HTTPS 连接。</p>"
        "    </div>"
        "    <div class='field'>"
        "      <label for='pve-port'>PVE 端口</label>"
        "      <input id='pve-port' name='pve_port' placeholder='默认 8006' value='");
    w.number(cfg && cfg->pvePort > 0 ? (int)cfg->pvePort : 8006);
    w.literal(
        "' autocomplete='off'>"
        "    </div>"
        "    <div class='field'>"
        "      <label for='pve-token-id'>API Token ID</label>"
        "      <input id='pve-token-id' name='pve_token_id' placeholder='例如：root@pam!dashboard' value='");
    w.escaped(cfg ? cfg->pveTokenId : "");
    w.literal(
        "' autocomplete='off'>"
        "      <p class='hint'>在 PVE 的“数据中心 → 权限 → API 令牌”创建，填写完整 Token ID。</p>"
        "    </div>"
        "    <div class='field'>"
        "      <label for='pve-token-secret'>API Token Secret</label>"
        "      <input id='pve-token-secret' name='pve_token_secret' placeholder='请输入 Token Secret' type='password' autocomplete='new-password'>"
        "      <p class='hint'>Secret 不会回显；留空表示保持已保存的 Token Secret。</p>"
        "    </div>"
        "    <div class='field'>"
        "      <label style='display:flex;align-items:center;gap:8px'><input id='pve-tls-verify' type='checkbox' name='pve_tls_verify' value='1'");
    if (cfg && cfg->pveTlsVerify) w.literal(" checked");
    w.literal(
        " style='width:18px;height:18px;padding:0;margin:0'> 校验 PVE HTTPS 证书</label>"
        "      <p class='hint'>自签名证书请保持不勾选。</p>"
        "    </div>"
        "  </div>");
}

void sendAlmanacSection(ChunkWriter& w, const DeviceConfig* cfg) {
    w.literal(
        "  <div class='form-section section-offline'>"
        "    <div class='section-heading'>"
        "      <span class='section-index'>05</span>"
        "      <div><h2>应用服务</h2><p>老黄历与附加功能</p></div>"
        "    </div>"
        "    <div class='field'>"
        "      <label for='alm-key'>天聚数行 API Key <em>选填</em></label>"
        "      <input id='alm-key' name='alm_key' placeholder='请输入天聚数行 API Key' value='");
    w.escaped(cfg ? cfg->almanacKey : "");
    w.literal(
        "' autocomplete='off'>"
        "      <p class='hint'>用于农历、干支、宜忌等传统文化信息。</p>"
        "    </div>"
        "  </div>"
        "  <div class='actions'>"
        "    <button class='submit' type='submit'>保存并连接</button>"
        "  </div>"
        "  <p id='save-status' class='save-status' role='status' aria-live='polite'><span class='activity-dot' aria-hidden='true'></span><span>正在保存设置并连接，请稍候…</span></p>"
        "</form>"
        "</section>");
}

void sendWifiScanSection(ChunkWriter& w) {
    if (w.error() != ESP_OK) return;

    w.literal(
        "<section class='wifi-section portal-panel'><div class='portal-panel-body'>"
        "<div class='section-title'><span>附近的 Wi-Fi（点击填入）</span></div>"
        "<div class='wifi-list'>");

    if (w.error() != ESP_OK) return;

    wifi_scan_config_t scan_config = {};
    esp_err_t scan_err = esp_wifi_scan_start(&scan_config, true);
    if (scan_err != ESP_OK) {
        w.literal("<p class='muted'>Wi-Fi 正在扫描，请稍后刷新页面。</p>");
    } else {
        uint16_t ap_count = 0;
        esp_err_t count_err = esp_wifi_scan_get_ap_num(&ap_count);
        if (count_err != ESP_OK) {
            w.literal("<p class='muted'>Wi-Fi 正在扫描，请稍后刷新页面。</p>");
        } else {
            if (ap_count > kMaxApCount) ap_count = kMaxApCount;
            if (ap_count == 0) {
                w.literal("<p class='muted'>没有发现可用的 Wi-Fi 网络。</p>");
            } else {
                wifi_ap_record_t* records = (wifi_ap_record_t*)heap_caps_malloc(
                    ap_count * sizeof(wifi_ap_record_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                if (!records) {
                    w.literal("<p class='muted'>无法读取 Wi-Fi 列表，请刷新重试。</p>");
                } else {
                    struct RecordGuard {
                        wifi_ap_record_t* ptr;
                        ~RecordGuard() { if (ptr) heap_caps_free(ptr); }
                    } guard = { records };

                    uint16_t record_count = ap_count;
                    esp_err_t records_err = esp_wifi_scan_get_ap_records(&record_count, records);
                    if (records_err != ESP_OK) {
                        w.literal("<p class='muted'>无法读取 Wi-Fi 列表，请刷新重试。</p>");
                    } else {
                        if (record_count > ap_count) record_count = ap_count;
                        for (uint16_t i = 0; i < record_count && w.error() == ESP_OK; ++i) {
                            if (records[i].ssid[0] == '\0') continue;
                            const char* ssid = (const char*)records[i].ssid;
                            size_t ssid_len = strnlen(ssid, sizeof(records[i].ssid) - 1);
                            if (ssid_len == 0) continue;
                            w.literal("<button type='button' class='wifi' data-ssid=\"");
                            w.escaped(ssid, ssid_len);
                            w.literal("\" onclick=\"pick(this.dataset.ssid)\"><span>");
                            w.escaped(ssid, ssid_len);
                            w.literal("</span><b>");
                            w.number((int)records[i].rssi);
                            w.literal(" dBm</b></button>");
                        }
                    }
                }
            }
        }
    }

    w.literal("</div></div></section>");
}

} // namespace

namespace portal_pages {

esp_err_t sendRootPage(httpd_req_t* req, const DeviceConfig* cfg, const char* apSsid) {
    ChunkWriter w(req);
    sendHead(w, "RLCD Dashboard 配网");

    w.literal(
        "<body><main class='portal-shell'>"
        "<header class='portal-header'><div class='brand-lockup'>"
        "<div class='brand-mark'>RL</div>"
        "<div class='brand-copy'><h1>RLCD Dashboard</h1>"
        "<p>网络、天气与应用设置</p></div></div>"
        "<div class='ap-meta'><span>设备热点</span><strong>");
    w.escaped(apSsid);
    w.literal("</strong></div></header>");

    sendNetworkSection(w, cfg);
    sendWeatherSection(w, cfg);
    sendSynologySection(w, cfg);
    sendPveSection(w, cfg);
    sendAlmanacSection(w, cfg);
    sendWifiScanSection(w);
    w.literal("</main></body></html>");
    return w.flush();
}

esp_err_t sendResultPage(httpd_req_t* req, const DeviceConfig* cfg,
                         const char* title, const char* body, const char* stateText) {
    ChunkWriter w(req);
    sendHead(w, "配网结果");
    w.literal("<body><main class='result-shell'><section class='portal-panel result-panel'>"
              "<div class='result-state'>");
    w.escaped(stateText);
    w.literal("</div><h1>");
    w.escaped(title);
    w.literal("</h1><p>");
    w.escaped(body);
    w.literal("</p><div class='meta'>Wi-Fi：");
    w.escaped(cfg ? cfg->wifiSSID : "");
    w.literal("<br>天气城市：");
    w.escaped(cfg ? cfg->location : "");
    w.literal("</div><a class='primary-link' href='/'>返回配网页</a></section></main></body></html>");
    return w.flush();
}

esp_err_t sendSavingPage(httpd_req_t* req, const char* ssid) {
    ChunkWriter w(req);
    sendHead(w, "正在保存");
    w.literal("<body data-page='saving'><main class='result-shell'><section class='portal-panel result-panel'>"
              "<div class='result-state'>验证中</div>"
              "<h1>正在验证网络配置</h1>"
              "<p>设备正在连接 Wi-Fi 并验证设置，请稍候…</p>"
              "<div class='meta'>Wi-Fi：");
    w.escaped(ssid);
    w.literal("</div><a class='primary-link' href='/'>返回配网页</a></section></main></body></html>");
    return w.flush();
}

} // namespace portal_pages
