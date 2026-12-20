#include "geo_lookup.h"
#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <miniz.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>

static size_t url_encode(const char *in, char *out, size_t out_cap) {
    size_t n = 0;
    for (const uint8_t *p = (const uint8_t *)in; *p && n + 4 < out_cap; p++) {
        uint8_t c = *p;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out[n++] = c;
        } else if (c == ' ') {
            out[n++] = '+';
        } else {
            n += snprintf(out + n, out_cap - n, "%%%02X", c);
        }
    }
    out[n] = '\0';
    return n;
}

static bool gzip_payload_range(const uint8_t *data, size_t len,
                               size_t *payload_offset, size_t *payload_len) {
    if (!data || !payload_offset || !payload_len) return false;
    if (len < 18 || data[0] != 0x1f || data[1] != 0x8b || data[2] != 8) return false;

    uint8_t flags = data[3];
    size_t pos = 10;
    if (flags & 0x04) {
        if (pos + 2 > len) return false;
        size_t extra_len = data[pos] | (data[pos + 1] << 8);
        pos += 2 + extra_len;
    }
    if (flags & 0x08) {
        while (pos < len && data[pos] != 0) pos++;
        if (pos < len) pos++;
    }
    if (flags & 0x10) {
        while (pos < len && data[pos] != 0) pos++;
        if (pos < len) pos++;
    }
    if (flags & 0x02) {
        if (pos + 2 > len) return false;
        pos += 2;
    }
    if (pos + 8 > len) return false;

    *payload_offset = pos;
    *payload_len = len - pos - 8;
    return true;
}

struct HttpResponseData2 {
    uint8_t *buf;
    size_t len;
    size_t cap;
};

static esp_err_t _geo_http_handler(esp_http_client_event_t *evt) {
    if (evt->event_id != HTTP_EVENT_ON_DATA || !evt->user_data) return ESP_OK;
    HttpResponseData2 *resp = (HttpResponseData2 *)evt->user_data;
    if (!evt->data || evt->data_len <= 0) return ESP_OK;
    size_t room = resp->cap - resp->len;
    size_t copy = (size_t)evt->data_len < room ? (size_t)evt->data_len : room;
    if (copy > 0) {
        memcpy(resp->buf + resp->len, evt->data, copy);
        resp->len += copy;
    }
    return ESP_OK;
}

static bool geo_http_get(const char *url, char *out, size_t out_len) {
    const size_t kTmpCap = 8192;
    uint8_t *tmp = (uint8_t *)malloc(kTmpCap);
    if (!tmp) { Serial.println("[Geo] tmp buf alloc failed"); return false; }

    esp_http_client_config_t config = {};
    config.url = url;
    config.event_handler = _geo_http_handler;
    config.timeout_ms = 10000;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    HttpResponseData2 resp = {tmp, 0, kTmpCap};
    config.user_data = &resp;

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) { free(tmp); return false; }

    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK || status != 200) {
        free(tmp);
        return false;
    }

    Serial.printf("[Geo] got %zu bytes\n", resp.len);

    bool is_gzip = resp.len >= 2 && tmp[0] == 0x1f && tmp[1] == 0x8b;
    if (is_gzip) {
        size_t payload_offset = 0, payload_len = 0;
        if (!gzip_payload_range(tmp, resp.len, &payload_offset, &payload_len)) {
            Serial.println("[Geo] gzip header invalid");
            free(tmp);
            return false;
        }
        size_t written = tinfl_decompress_mem_to_mem(
            out, out_len - 1,
            tmp + payload_offset, payload_len,
            TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
        free(tmp);
        if (written == TINFL_DECOMPRESS_MEM_TO_MEM_FAILED) {
            Serial.println("[Geo] gzip decompress failed");
            out[0] = '\0';
            return false;
        }
        out[written] = '\0';
        Serial.printf("[Geo] gzip OK: %zu -> %zu bytes\n", payload_len, written);
    } else {
        size_t copy = resp.len < out_len - 1 ? resp.len : out_len - 1;
        memcpy(out, tmp, copy);
        out[copy] = '\0';
        free(tmp);
    }
    return true;
}

bool GeoLookup::query(DeviceConfig& cfg) {
    if (strcmp(cfg.weatherSource, "open_meteo") == 0) {
        Serial.println("[Geo] Open-Meteo mode, skip GeoAPI");
        return false;
    }

    if (cfg.locationId[0]) {
        Serial.printf("[Geo] Already resolved: id=%s lat=%.4f lon=%.4f, skip\n",
            cfg.locationId, cfg.latitude, cfg.longitude);
        return true;
    }

    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[Geo] WiFi not connected");
        return false;
    }

    static char enc_location[128];
    url_encode(cfg.location, enc_location, sizeof(enc_location));

    static char url[512];
    snprintf(url, sizeof(url),
        "https://%s/geo/v2/city/lookup?location=%s&number=5&range=cn&key=%s",
        cfg.qweatherHost, enc_location, cfg.qweatherKey);

    Serial.printf("[Geo] Lookup city: %s\n", cfg.location);

    static char payload[4096];
    if (!geo_http_get(url, payload, sizeof(payload))) {
        Serial.println("[Geo] HTTP failed");
        return false;
    }

    DynamicJsonDocument doc(2048);
    DeserializationError err = deserializeJson(doc, payload);
    if (err) {
        Serial.printf("[Geo] JSON error: %s\n", err.c_str());
        return false;
    }

    const char* code = doc["code"];
    if (!code || strcmp(code, "200") != 0) {
        Serial.printf("[Geo] code=%s\n", code ? code : "null");
        return false;
    }

    JsonArray locations = doc["location"].as<JsonArray>();
    if (locations.isNull() || locations.size() == 0) {
        Serial.println("[Geo] no location results");
        return false;
    }

    JsonObject first = locations[0];
    const char* id = first["id"];
    const char* lat = first["lat"];
    const char* lon = first["lon"];

    if (id) {
        snprintf(cfg.locationId, sizeof(cfg.locationId), "%s", id);
        Serial.printf("[Geo] cityId=%s\n", cfg.locationId);
    }
    if (lat) cfg.latitude = atof(lat);
    if (lon) cfg.longitude = atof(lon);

    Serial.printf("[Geo] OK: lat=%.4f lon=%.4f id=%s\n",
        cfg.latitude, cfg.longitude,
        cfg.locationId[0] ? cfg.locationId : "null");
    return true;
}