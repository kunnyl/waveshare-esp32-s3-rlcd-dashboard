#include "synology_task.h"
#include "app_event_group.h"
#include "page_manager.h"
#include "pages/page_synology.h"
#include "utils/config_store.h"
#include "hal/wifi_mgr.h"
#include "core/data_provider.h"

#include <Arduino.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <ArduinoJson.h>

#include <ArduinoJson.h>

namespace {

static DataContext* s_ctx  = nullptr;
static DeviceConfig* s_cfg = nullptr;
static WifiMgr*     s_wifi = nullptr;
static ApiProvider* s_api  = nullptr;

static constexpr uint32_t kUtilIntervalMs   = 10000;
static constexpr uint32_t kSysIntervalMs    = 30000;
static constexpr uint32_t kStorIntervalMs   = 1800000;
static constexpr uint32_t kDockerIntervalMs = 1800000;
static constexpr uint32_t kCheckPeriodMs    = 1000;
static constexpr uint32_t kMaxRetryDelayMs  = 300000;

static char s_sid[128] = "";
static char s_syno_token[64] = "";
static char s_auth_path[32] = "entry.cgi";
static int s_auth_max_ver = 7;
static char s_sys_path[32] = "entry.cgi";
static int s_sys_max_ver = 3;
static char s_util_path[32] = "entry.cgi";
static int s_util_max_ver = 1;
static char s_stor_path[32] = "entry.cgi";
static int s_stor_max_ver = 1;
static bool s_pathsReady = false;
static bool s_sidValid = false;

static bool ensure_wifi() {
    if (!s_wifi || !s_wifi->isConnected()) {
        Serial.println("[Syno] WiFi not connected, connecting...");
        if (s_wifi && s_wifi->connect(15000)) {
            return true;
        }
        return false;
    }
    return true;
}

}

static bool ensure_sid() {
    if (!ensure_wifi()) return false;
    if (s_sidValid && strlen(s_sid) > 0) {
        return true;
    }

    char base[128];
    snprintf(base, sizeof(base), "%s://%s:%u/webapi",
        s_cfg->synoUseHTTPS ? "https" : "http",
        s_cfg->synoHost, s_cfg->synoPort);
    char url[512];

    if (!s_pathsReady) {
        Serial.println("[Syno] Api.Info query");
        snprintf(url, sizeof(url), "%s/query.cgi?api=SYNO.API.Info&method=query&version=1&query=SYNO.API.Auth,SYNO.Core.System,SYNO.Core.System.Utilization,SYNO.Storage.CGI.Storage", base);
        ArduinoJson::DynamicJsonDocument api_info(2048);
        if (!http_get_json(url, api_info)) {
            Serial.println("[Syno] Api.Info failed");
            return false;
        }
        if (api_info["data"].is<ArduinoJson::JsonObject>()) {
            auto data = api_info["data"];
            if (data.containsKey("SYNO.API.Auth")) {
                strlcpy(s_auth_path, data["SYNO.API.Auth"]["path"] | "entry.cgi", sizeof(s_auth_path));
                s_auth_max_ver = data["SYNO.API.Auth"]["maxVersion"] | 7;
            }
            if (data.containsKey("SYNO.Core.System")) {
                strlcpy(s_sys_path, data["SYNO.Core.System"]["path"] | "entry.cgi", sizeof(s_sys_path));
                s_sys_max_ver = data["SYNO.Core.System"]["maxVersion"] | 3;
            }
            if (data.containsKey("SYNO.Core.System.Utilization")) {
                strlcpy(s_util_path, data["SYNO.Core.System.Utilization"]["path"] | "entry.cgi", sizeof(s_util_path));
                s_util_max_ver = data["SYNO.Core.System.Utilization"]["maxVersion"] | 1;
            }
            if (data.containsKey("SYNO.Storage.CGI.Storage")) {
                strlcpy(s_stor_path, data["SYNO.Storage.CGI.Storage"]["path"] | "entry.cgi", sizeof(s_stor_path));
                s_stor_max_ver = data["SYNO.Storage.CGI.Storage"]["maxVersion"] | 1;
            }
        }
        s_pathsReady = true;
        Serial.printf("[Syno] paths: auth=%s v%d sys=%s v%d util=%s v%d stor=%s v%d\n",
            s_auth_path, s_auth_max_ver, s_sys_path, s_sys_max_ver, s_util_path, s_util_max_ver, s_stor_path, s_stor_max_ver);
    }

    Serial.println("[Syno] login");
    snprintf(url, sizeof(url),
        "%s/%s?api=SYNO.API.Auth&method=login&version=%d&account=%s&passwd=%s&session=DSM&format=sid",
        base, s_auth_path, s_auth_max_ver, s_cfg->synoUser, s_cfg->synoPasswd);
    ArduinoJson::DynamicJsonDocument login_doc(512);
    if (!http_get_json(url, login_doc) || !login_doc["success"].as<bool>()) {
        int code = login_doc["error"]["code"] | -1;
        Serial.printf("[Syno] login failed code=%d\n", code);
        s_sidValid = false;
        return false;
    }
    strlcpy(s_sid, login_doc["data"]["sid"] | "", sizeof(s_sid));
    s_syno_token[0] = 0;
    s_sidValid = true;
    Serial.printf("[Syno] login OK sid_len=%u sid=[%s]\n", (unsigned)strlen(s_sid), s_sid);
    return true;
}

static char s_params[384];
static void make_params() {
    snprintf(s_params, sizeof(s_params), "_sid=%s", s_sid);
    if (strlen(s_syno_token) > 0) {
        strncat(s_params, "&SynoToken=", sizeof(s_params) - strlen(s_params) - 1);
        strncat(s_params, s_syno_token, sizeof(s_params) - strlen(s_params) - 1);
    }
}

static bool check_syno_ok(const JsonDocument& doc) {
    if (!doc["success"].as<bool>()) {
        int code = doc["error"]["code"] | -1;
        Serial.printf("[Syno] API error code=%d full=%s\n", code, doc.as<String>().c_str());
        if (code == 400) {
            Serial.println("[Syno] code 400 -> invalidate sid");
            s_sidValid = false;
        }
        return false;
    }
    return true;
}

static bool fetch_system_info() {
    if (!ensure_sid()) return false;
    char base[128];
    snprintf(base, sizeof(base), "%s://%s:%u/webapi",
        s_cfg->synoUseHTTPS ? "https" : "http", s_cfg->synoHost, s_cfg->synoPort);
    make_params();
    char url[512];
    snprintf(url, sizeof(url), "%s/%s?api=SYNO.Core.System&method=info&version=%d&%s",
        base, s_sys_path, s_sys_max_ver, s_params);
    ArduinoJson::DynamicJsonDocument sys_doc(2048);
    if (!http_get_json(url, sys_doc) || !check_syno_ok(sys_doc)) return false;
    auto data = sys_doc["data"];
    s_ctx->lock();
    strlcpy(s_ctx->nas.model, data["model"] | "", sizeof(s_ctx->nas.model));
    strlcpy(s_ctx->nas.firmware, data["firmware_ver"] | "", sizeof(s_ctx->nas.firmware));
    const char* uptime_str = data["up_time"] | "";
    int hh = 0, mm = 0, ss = 0;
    if (sscanf(uptime_str, "%d:%d:%d", &hh, &mm, &ss) == 3) {
        s_ctx->nas.upTimeSec = (uint32_t)hh * 3600 + mm * 60 + ss;
    }
    s_ctx->nas.sysTemp = data["sys_temp"] | -1;
    s_ctx->nas.valid = true;
    s_ctx->nas.dirty = true;
    s_ctx->nas.consecutiveFailures = 0;
    s_ctx->unlock();
    Serial.printf("[Syno] System: model=%s up=%us sysTemp=%dC\n",
        s_ctx->nas.model, s_ctx->nas.upTimeSec, s_ctx->nas.sysTemp);
    return true;
}

static bool fetch_utilization() {
    if (!ensure_sid()) return false;
    char base[128];
    snprintf(base, sizeof(base), "%s://%s:%u/webapi",
        s_cfg->synoUseHTTPS ? "https" : "http", s_cfg->synoHost, s_cfg->synoPort);
    make_params();
    char url[512];
    snprintf(url, sizeof(url), "%s/%s?api=SYNO.Core.System.Utilization&method=get&version=%d&%s",
        base, s_util_path, s_util_max_ver, s_params);
    ArduinoJson::DynamicJsonDocument util_doc(8192);
    if (!http_get_json(url, util_doc) || !check_syno_ok(util_doc)) return false;
    auto data = util_doc["data"];
    float user_load = data["cpu"]["user_load"] | 0;
    float sys_load = data["cpu"]["system_load"] | 0;
    float other_load = data["cpu"]["other_load"] | 0;
    float cpu = user_load + sys_load + other_load;
    float mem = data["memory"]["real_usage"] | 0;
    float rx = 0, tx = 0;
    auto nets = data["network"].as<ArduinoJson::JsonArray>();
    for (auto n : nets) {
        const char* dev = n["device"] | "";
        if (strcmp(dev, "total") == 0) {
            rx = n["rx"] | 0;
            tx = n["tx"] | 0;
            break;
        }
    }
    s_ctx->lock();
    s_ctx->nas.cpuUsage = cpu;
    s_ctx->nas.memUsage = mem;
    s_ctx->nas.netRxBps = rx;
    s_ctx->nas.netTxBps = tx;
    s_ctx->nas.valid = true;
    s_ctx->nas.dirty = true;
    s_ctx->nas.consecutiveFailures = 0;
    s_ctx->unlock();
    Serial.printf("[Syno] Util: cpu=%.1f%% mem=%.1f%% rx=%.0f tx=%.0f B/s\n", cpu, mem, rx, tx);
    return true;
}

static bool fetch_storage() {
    if (!ensure_sid()) return false;
    char base[128];
    snprintf(base, sizeof(base), "%s://%s:%u/webapi",
        s_cfg->synoUseHTTPS ? "https" : "http", s_cfg->synoHost, s_cfg->synoPort);
    make_params();
    char url[512];
    snprintf(url, sizeof(url), "%s/%s?api=SYNO.Storage.CGI.Storage&method=load_info&version=%d&%s",
        base, s_stor_path, s_stor_max_ver, s_params);
    ArduinoJson::DynamicJsonDocument stor_doc(32768);
    if (!http_get_json(url, stor_doc) || !check_syno_ok(stor_doc)) return false;
    auto data = stor_doc["data"];
    auto disks = data["disks"].as<ArduinoJson::JsonArray>();
    int dc = 0;
    s_ctx->lock();
    for (auto d : disks) {
        if (dc >= DataContext::kMaxNasDisks) break;
        auto& disk = s_ctx->nas.disks[dc];
        strlcpy(disk.name, d["name"] | "", sizeof(disk.name));
        const char* vendor = d["vendor"] | "";
        auto st_v = d["size_total"];
        uint64_t size_total = st_v.is<const char*>()
            ? strtoull(st_v.as<const char*>(), NULL, 10)
            : (uint64_t)st_v.as<unsigned long long>();
        float size_gb = (float)size_total / (1024.0f * 1024.0f * 1024.0f);
        disk.sizeGB = size_gb;
        const char* brand = "??";
        if (strstr(vendor, "WDC")) brand = "WD";
        else if (strstr(vendor, "Seagate")) brand = "ST";
        else if (strstr(vendor, "TOSHIBA")) brand = "TOS";
        else if (strstr(vendor, "Samsung")) brand = "SS";
        else if (strlen(vendor) > 0) brand = vendor;
        int size_tb = (int)(size_gb / 1024.0f + 0.5f);
        int size_final = size_tb >= 1 ? size_tb : (int)(size_gb + 0.5f);
        const char* unit = size_tb >= 1 ? "TB" : "GB";
        snprintf(disk.model_short, sizeof(disk.model_short), "%s%d%s", brand, size_final, unit);
        strlcpy(disk.vendor, vendor, sizeof(disk.vendor));
        disk.temp = d["temp"] | -1;
        strlcpy(disk.status, d["status"] | "", sizeof(disk.status));
        strlcpy(disk.smart, d["smart_status"] | "", sizeof(disk.smart));
        dc++;
    }
    s_ctx->nas.diskCount = dc;
    auto vols = data["volumes"].as<ArduinoJson::JsonArray>();
    int vc = 0;
    for (auto v : vols) {
        if (vc >= DataContext::kMaxNasVols) break;
        auto& vol = s_ctx->nas.volumes[vc];
        strlcpy(vol.id, v["id"] | "", sizeof(vol.id));
        strlcpy(vol.path, v["vol_path"] | "", sizeof(vol.path));
        strlcpy(vol.status, v["status"] | "", sizeof(vol.status));
        auto size = v["size"];
        auto t_v = size["total"];
        auto u_v = size["used"];
        uint64_t total = t_v.is<const char*>()
            ? strtoull(t_v.as<const char*>(), NULL, 10)
            : (uint64_t)t_v.as<unsigned long long>();
        uint64_t used = u_v.is<const char*>()
            ? strtoull(u_v.as<const char*>(), NULL, 10)
            : (uint64_t)u_v.as<unsigned long long>();
        vol.totalGB = (float)total / (1024.0f * 1024.0f * 1024.0f);
        vol.usedGB = (float)used / (1024.0f * 1024.0f * 1024.0f);
        vol.usedPct = total > 0 ? (float)used / (float)total * 100.0f : 0;
        vc++;
    }
    s_ctx->nas.volCount = vc;
    s_ctx->nas.valid = true;
    s_ctx->nas.dirty = true;
    s_ctx->nas.consecutiveFailures = 0;
    s_ctx->unlock();
    Serial.printf("[Syno] Storage: disks=%d vols=%d\n", dc, vc);
    return true;
}

static bool fetch_docker() {
    if (s_cfg->synoDockerPort == 0 || strlen(s_cfg->synoHost) == 0) {
        s_ctx->lock();
        s_ctx->nas.dockerValid = false;
        s_ctx->unlock();
        return false;
    }
    if (!ensure_wifi()) return false;
    char docker_url[256];
    snprintf(docker_url, sizeof(docker_url), "%s://%s:%u/containers/json?all=1",
        s_cfg->synoUseHTTPS ? "https" : "http", s_cfg->synoHost, s_cfg->synoDockerPort);
    ArduinoJson::DynamicJsonDocument dock_doc(65536);
    if (!http_get_json(docker_url, dock_doc)) {
        Serial.println("[Syno] docker fetch failed");
        return false;
    }
    if (!dock_doc.is<ArduinoJson::JsonArray>()) {
        Serial.println("[Syno] docker bad response");
        return false;
    }
    int run = 0, stop = 0, err = 0, created = 0, total = 0;
    for (auto c : dock_doc.as<ArduinoJson::JsonArray>()) {
        total++;
        const char* state = c["State"] | "";
        if (strcmp(state, "running") == 0) run++;
        else if (strcmp(state, "error") == 0 || strcmp(state, "restarting") == 0) err++;
        else if (strcmp(state, "created") == 0) created++;
        else stop++;
    }
    s_ctx->lock();
    s_ctx->nas.dockerTotal = total;
    s_ctx->nas.dockerRunning = run;
    s_ctx->nas.dockerStopped = stop;
    s_ctx->nas.dockerError = err;
    s_ctx->nas.dockerCreated = created;
    s_ctx->nas.dockerValid = true;
    s_ctx->nas.valid = true;
    s_ctx->nas.dirty = true;
    s_ctx->nas.consecutiveFailures = 0;
    s_ctx->unlock();
    Serial.printf("[Syno] docker: total=%d run=%d stop=%d err=%d\n", total, run, stop, err);
    return true;
}


static volatile bool s_syno_fetching = false;

static bool do_full_fetch() {
    while (s_syno_fetching) vTaskDelay(pdMS_TO_TICKS(100));
    s_syno_fetching = true;
    Serial.println("[Syno] FORCE full fetch");
    bool stor_ok = false, sys_ok = false, util_ok = false, docker_ok = false;
    uint32_t now = millis();
    if (fetch_storage()) stor_ok = true;
    if (fetch_system_info()) sys_ok = true;
    if (fetch_utilization()) util_ok = true;
    if (fetch_docker()) docker_ok = true;
    bool all_ok = stor_ok && sys_ok && util_ok;
    s_ctx->lock();
    s_ctx->nas.valid = stor_ok;
    if (stor_ok) {
        s_ctx->nas.dirty = true;
        s_ctx->nas.lastFetchMs = now;
        s_ctx->nas.consecutiveFailures = 0;
        Serial.printf("[Syno] FORCE OK stor=%d sys=%d util=%d docker=%d\n",
            stor_ok, sys_ok, util_ok, docker_ok);
    } else {
        s_ctx->nas.consecutiveFailures++;
        Serial.printf("[Syno] FORCE FAILED storage consecutive=%u\n", s_ctx->nas.consecutiveFailures);
    }
    s_ctx->unlock();
    s_syno_fetching = false;
    return stor_ok;
}

static void syno_task(void*) {
    Serial.println("[Syno] task started");

    uint32_t last_util = 0, last_sys = 0, last_stor = 0, last_docker = 0;
    bool force_fetch = true;
    bool prev_visible = false;

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(kCheckPeriodMs));

        bool visible = (app_event_group_wait_bits(kSynoPageVisibleBit, pdFALSE, pdTRUE, 0) & kSynoPageVisibleBit) != 0;
        if (!visible) {
            prev_visible = false;
            continue;
        }

        if (!prev_visible) {
            Serial.println("[Syno] Page became visible -> force full fetch");
            force_fetch = true;
        }
        prev_visible = true;

        uint32_t now = millis();

        if (force_fetch) {
            s_ctx->lock();
            bool have_storage = s_ctx->nas.valid && s_ctx->nas.diskCount > 0;
            s_ctx->unlock();
            if (have_storage) {
                Serial.println("[Syno] FORCE skip - storage already cached");
                force_fetch = false;
                last_util = last_sys = last_stor = last_docker = millis();
                continue;
            }
            if (!ensure_wifi()) {
                Serial.println("[Syno] FORCE waiting for WiFi...");
                vTaskDelay(pdMS_TO_TICKS(3000));
                continue;
            }
            while (s_syno_fetching) {
                Serial.println("[Syno] FORCE waiting for weather_task...");
                vTaskDelay(pdMS_TO_TICKS(150));
                s_ctx->lock();
                bool already = s_ctx->nas.valid && s_ctx->nas.diskCount > 0;
                s_ctx->unlock();
                if (already) {
                    Serial.println("[Syno] FORCE weather_task already got storage");
                    break;
                }
            }
            force_fetch = false;
            s_syno_fetching = true;
            Serial.println("[Syno] FORCE storage-only fetch for immediate page show");
            fetch_storage();
            s_syno_fetching = false;
            s_ctx->lock();
            if (s_ctx->nas.valid) {
                s_ctx->nas.dirty = true;
                Serial.println("[Syno] FORCE storage OK - rendering");
            }
            s_ctx->unlock();
            last_stor = millis();
            continue;
        }

        if (!s_wifi || !s_wifi->isConnected()) {
            if (!ensure_wifi()) {
                Serial.println("[Syno] waiting for WiFi...");
                vTaskDelay(pdMS_TO_TICKS(3000));
                continue;
            }
        }

        bool any_ok = false;

        if (now - last_util >= kUtilIntervalMs) {
            if (fetch_utilization()) { any_ok = true; last_util = now; }
            else last_util = now - kUtilIntervalMs + 5000;
        }
        if (now - last_sys >= kSysIntervalMs) {
            if (fetch_system_info()) { any_ok = true; last_sys = now; }
            else last_sys = now - kSysIntervalMs + 5000;
        }
        if (now - last_stor >= kStorIntervalMs) {
            if (fetch_storage()) { any_ok = true; last_stor = now; }
            else last_stor = now - kStorIntervalMs + 30000;
        }
        if (now - last_docker >= kDockerIntervalMs) {
            if (fetch_docker()) { any_ok = true; last_docker = now; }
            else last_docker = now - kDockerIntervalMs + 30000;
        }

        if (any_ok) {
            s_ctx->lock();
            s_ctx->nas.valid = true;
            s_ctx->nas.dirty = true;
            s_ctx->nas.lastFetchMs = now;
            s_ctx->nas.consecutiveFailures = 0;
            s_ctx->unlock();
        }
    }
}

namespace SynologyTask {

bool start(SystemDeps& deps) {
    s_ctx  = deps.ctx;
    s_cfg  = deps.cfg;
    s_wifi = deps.wifi;
    s_api  = deps.api;

    if (strlen(s_cfg->synoHost) == 0 || strlen(s_cfg->synoUser) == 0) {
        Serial.println("[Syno] not configured, task not started");
        return true;
    }

    BaseType_t ret = xTaskCreatePinnedToCore(
        syno_task, "syno_task", 8192, nullptr, 2, nullptr, 1);
    if (ret != pdPASS) {
        Serial.println("[Syno] task create FAILED");
        return false;
    }
    Serial.println("[Syno] task created OK");
    return true;
}

void refresh_all() {
    if (!s_ctx || !s_cfg) return;
    if (strlen(s_cfg->synoHost) == 0 || strlen(s_cfg->synoUser) == 0) return;
    if (!s_wifi || !s_wifi->isConnected()) return;
    do_full_fetch();
}

}