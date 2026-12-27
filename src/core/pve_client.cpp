#include "pve_client.h"
#include "net_lock.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

constexpr size_t kHttpBufCap = 65536;
constexpr int kHttpTimeoutMs = 8000;

struct PveBodyBuf {
    uint8_t* data;
    size_t len;
    size_t cap;
    bool overflow;
};

esp_err_t pve_http_event_handler(esp_http_client_event_t* evt) {
    if (evt->event_id != HTTP_EVENT_ON_DATA || !evt->user_data) return ESP_OK;
    auto* resp = static_cast<PveBodyBuf*>(evt->user_data);
    if (!evt->data || evt->data_len <= 0) return ESP_OK;
    size_t room = resp->len < resp->cap ? resp->cap - resp->len : 0;
    size_t copy = static_cast<size_t>(evt->data_len) < room
                      ? static_cast<size_t>(evt->data_len)
                      : room;
    if (copy > 0) {
        memcpy(resp->data + resp->len, evt->data, copy);
        resp->len += copy;
    }
    if (copy < static_cast<size_t>(evt->data_len)) {
        resp->overflow = true;
    }
    return ESP_OK;
}

struct HttpResult {
    int status;
    size_t len;
    bool ok;
};

HttpResult pve_http_get(const DeviceConfig& cfg, const char* path, uint8_t* buf, size_t cap) {
    HttpResult result = {0, 0, false};
    char url[320];
    snprintf(url, sizeof(url), "https://%s:%u%s",
             cfg.pveHost, static_cast<unsigned>(cfg.pvePort), path);

    PveBodyBuf body = {buf, 0, cap, false};
    if (cap > 0) buf[0] = '\0';

    esp_http_client_config_t config = {};
    config.url = url;
    config.method = HTTP_METHOD_GET;
    config.timeout_ms = kHttpTimeoutMs;
    config.event_handler = pve_http_event_handler;
    config.user_data = &body;
    if (cfg.pveTlsVerify) {
        config.crt_bundle_attach = esp_crt_bundle_attach;
        config.skip_cert_common_name_check = false;
    } else {
        config.skip_cert_common_name_check = true;
    }

    char auth[300];
    snprintf(auth, sizeof(auth), "PVEAPIToken=%s=%s",
             cfg.pveTokenId, cfg.pveTokenSecret);

    NetLock::Guard net_guard;

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        memset(auth, 0, sizeof(auth));
        Serial.printf("[PVE] HTTP init failed path=%s\n", path);
        return result;
    }

    esp_http_client_set_header(client, "Authorization", auth);
    esp_http_client_set_header(client, "Accept", "application/json");
    memset(auth, 0, sizeof(auth));

    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        Serial.printf("[PVE] HTTP error err=%d path=%s\n", static_cast<int>(err), path);
        return result;
    }

    result.status = status;
    result.len = body.len;
    result.ok = (status == 200 && !body.overflow && body.len > 0);
    if (body.overflow) {
        Serial.printf("[PVE] response too large path=%s\n", path);
    }
    Serial.printf("[PVE] GET %s status=%d len=%u\n",
                  path, status, static_cast<unsigned>(body.len));
    return result;
}

uint64_t json_u64(ArduinoJson::JsonVariantConst v) {
    if (v.is<const char*>()) {
        const char* s = v.as<const char*>();
        return s ? strtoull(s, nullptr, 10) : 0;
    }
    if (v.isNull() || v.isUnbound()) return 0;
    // PVE returns large byte counts as JSON integers; convert through double
    // because most values fit exactly below 2^53.
    double d = v.as<double>();
    if (!(d > 0.0)) return 0;
    return static_cast<uint64_t>(d + 0.5);
}

int clamp_pct(double value) {
    if (!(value > 0.0)) return 0;
    long p = lround(value);
    if (p < 0) p = 0;
    if (p > 100) p = 100;
    return static_cast<int>(p);
}

int usage_pct(uint64_t used, uint64_t total) {
    if (total == 0) return 0;
    double pct = (static_cast<double>(used) * 100.0) / static_cast<double>(total);
    return clamp_pct(pct);
}

bool is_true_flag(ArduinoJson::JsonVariantConst v) {
    if (v.isNull()) return false;
    if (v.is<const char*>()) {
        const char* s = v.as<const char*>();
        return s && (strcmp(s, "1") == 0 || strcasecmp(s, "true") == 0);
    }
    if (v.is<bool>()) return v.as<bool>();
    return v.as<long>() != 0;
}

float load_value(ArduinoJson::JsonVariantConst v) {
    if (v.is<const char*>()) {
        const char* s = v.as<const char*>();
        return s ? strtof(s, nullptr) : 0.0f;
    }
    return v.as<float>();
}

constexpr int kMaxStoppedEntries = 16;

struct StoppedEntry {
    int vmid;
    char name[DataContext::kPveGuestNameLen];
};

void insert_stopped_entry(StoppedEntry* entries, int& count, int vmid, const char* name) {
    if (count >= kMaxStoppedEntries && vmid >= entries[count - 1].vmid) return;
    int pos = count < kMaxStoppedEntries ? count : kMaxStoppedEntries - 1;
    while (pos > 0 && entries[pos - 1].vmid > vmid) {
        entries[pos] = entries[pos - 1];
        --pos;
    }
    entries[pos].vmid = vmid;
    strlcpy(entries[pos].name, name ? name : "--", sizeof(entries[pos].name));
    if (count < kMaxStoppedEntries) ++count;
}

void append_stopped_name(char* out, size_t out_len, const char* name) {
    if (!out || out_len == 0) return;
    if (!name || !name[0]) name = "--";
    size_t used = strlen(out);
    size_t add_len = strlen(name);
    size_t sep = used > 0 ? 1 : 0;
    if (used + sep + add_len >= out_len) return;
    if (sep) {
        out[used++] = '/';
        out[used] = '\0';
    }
    strncat(out, name, out_len - used - 1);
}

PveClient::Result fetch_nodes(const DeviceConfig& cfg, uint8_t* buf, size_t cap,
                              char* node_out, size_t node_out_len) {
    HttpResult http = pve_http_get(cfg, "/api2/json/nodes", buf, cap);
    if (!http.ok) {
        if (http.status == 401 || http.status == 403) return PveClient::Result::TokenInvalid;
        return PveClient::Result::Offline;
    }
    if (http.len >= cap) return PveClient::Result::Offline;
    buf[http.len] = '\0';

    ArduinoJson::DynamicJsonDocument doc(4096);
    DeserializationError err = deserializeJson(doc, reinterpret_cast<char*>(buf), http.len);
    if (err) {
        Serial.printf("[PVE] nodes JSON error: %s\n", err.c_str());
        return PveClient::Result::ParseError;
    }
    auto nodes = doc["data"].as<ArduinoJson::JsonArray>();
    if (nodes.isNull()) return PveClient::Result::ParseError;

    const char* first_node = nullptr;
    const char* online_node = nullptr;
    for (auto item : nodes) {
        const char* name = item["node"] | "";
        if (!name[0]) continue;
        if (!first_node) first_node = name;
        const char* status = item["status"] | "";
        if (strcmp(status, "online") == 0) {
            online_node = name;
            break;
        }
    }
    const char* chosen = online_node ? online_node : first_node;
    if (!chosen || !chosen[0]) return PveClient::Result::ParseError;
    strlcpy(node_out, chosen, node_out_len);
    return PveClient::Result::Ok;
}

PveClient::Result fetch_status(const DeviceConfig& cfg, const char* node,
                               uint8_t* buf, size_t cap, DataContext::PveData& out) {
    char path[128];
    snprintf(path, sizeof(path), "/api2/json/nodes/%s/status", node);
    HttpResult http = pve_http_get(cfg, path, buf, cap);
    if (!http.ok) {
        if (http.status == 401 || http.status == 403) return PveClient::Result::TokenInvalid;
        return PveClient::Result::Offline;
    }
    if (http.len >= cap) return PveClient::Result::Offline;
    buf[http.len] = '\0';

    ArduinoJson::DynamicJsonDocument doc(4096);
    DeserializationError err = deserializeJson(doc, reinterpret_cast<char*>(buf), http.len);
    if (err) {
        Serial.printf("[PVE] status JSON error: %s\n", err.c_str());
        return PveClient::Result::ParseError;
    }
    auto data = doc["data"];
    if (data.isNull()) return PveClient::Result::ParseError;

    double cpu = data["cpu"] | 0.0;
    out.cpuPct = static_cast<uint8_t>(clamp_pct(cpu * 100.0));

    auto memory = data["memory"];
    uint64_t mem_used = json_u64(memory["used"]);
    uint64_t mem_total = json_u64(memory["total"]);
    out.memPct = static_cast<uint8_t>(usage_pct(mem_used, mem_total));

    auto rootfs = data["rootfs"];
    uint64_t root_used = json_u64(rootfs["used"]);
    uint64_t root_total = json_u64(rootfs["total"]);
    out.rootfsValid = root_total > 0;
    out.rootfsPct = static_cast<uint8_t>(usage_pct(root_used, root_total));

    out.uptimeSec = static_cast<uint32_t>(json_u64(data["uptime"]));
    out.cores = data["cpuinfo"]["cpus"] | 0;
    if (out.cores <= 0) out.cores = data["cpuinfo"]["cores"] | 0;
    out.load1 = load_value(data["loadavg"][0]);
    return PveClient::Result::Ok;
}

void insert_running_guest(DataContext::PveData& out, const DataContext::PveGuest& guest, int& stored) {
    int max_slots = DataContext::kMaxPveSlots;
    if (stored < max_slots) {
        int pos = stored;
        while (pos > 0 && out.guests[pos - 1].vmid > guest.vmid) {
            out.guests[pos] = out.guests[pos - 1];
            --pos;
        }
        out.guests[pos] = guest;
        ++stored;
    } else if (guest.vmid < out.guests[max_slots - 1].vmid) {
        int pos = max_slots - 1;
        while (pos > 0 && out.guests[pos - 1].vmid > guest.vmid) {
            out.guests[pos] = out.guests[pos - 1];
            --pos;
        }
        out.guests[pos] = guest;
    }
}

PveClient::Result fetch_guests(const DeviceConfig& cfg, uint8_t* buf, size_t cap,
                               DataContext::PveData& out) {
    HttpResult http = pve_http_get(cfg, "/api2/json/cluster/resources?type=vm", buf, cap);
    if (!http.ok) {
        if (http.status == 401 || http.status == 403) return PveClient::Result::TokenInvalid;
        return PveClient::Result::Offline;
    }
    if (http.len >= cap) return PveClient::Result::Offline;
    buf[http.len] = '\0';

    ArduinoJson::DynamicJsonDocument doc(16384);
    DeserializationError err = deserializeJson(doc, reinterpret_cast<char*>(buf), http.len);
    if (err) {
        Serial.printf("[PVE] resources JSON error: %s\n", err.c_str());
        return PveClient::Result::ParseError;
    }
    auto rows = doc["data"].as<ArduinoJson::JsonArray>();
    if (rows.isNull()) return PveClient::Result::ParseError;

    int stored = 0;
    int running_total = 0;
    int stopped_count = 0;
    StoppedEntry stopped_entries[kMaxStoppedEntries];
    int stopped_entries_count = 0;
    for (auto row : rows) {
        if (is_true_flag(row["template"])) continue;
        const char* type = row["type"] | "";
        if (strcmp(type, "qemu") != 0 && strcmp(type, "lxc") != 0) continue;
        int vmid = row["vmid"] | 0;
        if (vmid <= 0) continue;
        const char* status = row["status"] | "";
        const char* name = row["name"] | "";
        if (!name[0]) name = "--";

        if (strcmp(status, "running") == 0) {
            ++running_total;
            DataContext::PveGuest guest = {};
            guest.vmid = vmid;
            strlcpy(guest.name, name, sizeof(guest.name));
            strlcpy(guest.type, type, sizeof(guest.type));
            double cpu = row["cpu"] | 0.0;
            guest.cpuPct = static_cast<uint8_t>(clamp_pct(cpu * 100.0));
            uint64_t mem = json_u64(row["mem"]);
            uint64_t maxmem = json_u64(row["maxmem"]);
            guest.memPct = static_cast<uint8_t>(usage_pct(mem, maxmem));
            insert_running_guest(out, guest, stored);
        } else if (strcmp(status, "stopped") == 0) {
            ++stopped_count;
            insert_stopped_entry(stopped_entries, stopped_entries_count, vmid, name);
        }
    }
    for (int i = 0; i < stopped_entries_count; ++i) {
        append_stopped_name(out.stoppedNames, sizeof(out.stoppedNames), stopped_entries[i].name);
    }
    out.runningTotal = running_total;
    out.stoppedCount = stopped_count;
    out.guestCount = stored;
    return PveClient::Result::Ok;
}

}

namespace PveClient {

bool configured(const DeviceConfig& cfg) {
    return cfg.pveHost[0] != '\0' &&
           cfg.pveTokenId[0] != '\0' &&
           cfg.pveTokenSecret[0] != '\0';
}

const char* resultName(Result result) {
    switch (result) {
        case Result::Ok: return "ok";
        case Result::TokenInvalid: return "token-invalid";
        case Result::Offline: return "offline";
        case Result::NotConfigured: return "not-configured";
        case Result::ParseError: return "parse-error";
    }
    return "unknown";
}

Result fetch(const DeviceConfig& cfg, DataContext::PveData& out, int* httpStatusOut) {
    if (httpStatusOut) *httpStatusOut = 0;
    if (!configured(cfg)) return Result::NotConfigured;

    memset(&out, 0, sizeof(out));

    uint8_t* buf = static_cast<uint8_t*>(
        heap_caps_malloc(kHttpBufCap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!buf) {
        buf = static_cast<uint8_t*>(heap_caps_malloc(kHttpBufCap, MALLOC_CAP_8BIT));
    }
    if (!buf) {
        Serial.println("[PVE] response buffer alloc failed");
        return Result::Offline;
    }

    Result result = fetch_nodes(cfg, buf, kHttpBufCap, out.node, sizeof(out.node));
    if (result == Result::Ok) {
        result = fetch_status(cfg, out.node, buf, kHttpBufCap, out);
    }
    if (result == Result::Ok) {
        result = fetch_guests(cfg, buf, kHttpBufCap, out);
    }

    free(buf);
    return result;
}

}
