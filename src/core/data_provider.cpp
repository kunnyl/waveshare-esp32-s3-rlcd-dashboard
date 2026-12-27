#include "data_provider.h"
#include "net_lock.h"
#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <miniz.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>

static const char* kCityCode = "101010100";

// Sequential weather/HTTP requests share one PSRAM workspace instead of
// keeping ~39KB of URL/payload buffers in internal .bss.
struct HttpTextWorkspace {
    char url[512];
    char payload[16384];
};

static HttpTextWorkspace* http_text_workspace() {
    static HttpTextWorkspace* s_ws = nullptr;
    if (!s_ws) {
        s_ws = static_cast<HttpTextWorkspace*>(
            heap_caps_malloc(sizeof(HttpTextWorkspace), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!s_ws) {
            Serial.println("[HTTP] PSRAM workspace alloc failed");
        } else {
            Serial.printf("[HTTP] PSRAM workspace ready: %u bytes\n",
                (unsigned)sizeof(HttpTextWorkspace));
        }
    }
    return s_ws;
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

struct HttpResponseData {
    uint8_t *buf;
    size_t len;
    size_t cap;
};

static esp_err_t _http_event_handler(esp_http_client_event_t *evt) {
    if (evt->event_id != HTTP_EVENT_ON_DATA || !evt->user_data) return ESP_OK;
    HttpResponseData *resp = (HttpResponseData *)evt->user_data;
    if (!evt->data || evt->data_len <= 0) return ESP_OK;
    size_t room = resp->cap - resp->len;
    size_t copy = (size_t)evt->data_len < room ? (size_t)evt->data_len : room;
    if (copy > 0) {
        memcpy(resp->buf + resp->len, evt->data, copy);
        resp->len += copy;
    }
    return ESP_OK;
}

static bool http_get_text(const char *url, char *out, size_t out_len, int timeout_ms = 10000) {
    NetLock::Guard net_guard;
    const size_t kTmpCap = 8192;
    uint8_t *tmp = (uint8_t *)heap_caps_malloc(kTmpCap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!tmp) {
        Serial.println("[HTTP] tmp buf alloc failed");
        return false;
    }

    esp_http_client_config_t config = {};
    config.url = url;
    config.event_handler = _http_event_handler;
    config.timeout_ms = timeout_ms;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    HttpResponseData resp = {tmp, 0, kTmpCap};
    config.user_data = &resp;

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        Serial.printf("[HTTP] init failed for %s\n", url);
        free(tmp);
        return false;
    }

    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        Serial.printf("[HTTP] perform failed err=%d url=%s\n", err, url);
        free(tmp);
        return false;
    }
    if (status != 200) {
        Serial.printf("[HTTP] status=%d url=%s\n", status, url);
        free(tmp);
        return false;
    }

    Serial.printf("[HTTP] got %zu bytes\n", resp.len);

    bool is_gzip = resp.len >= 2 && tmp[0] == 0x1f && tmp[1] == 0x8b;
    if (is_gzip) {
        size_t payload_offset = 0, payload_len = 0;
        if (!gzip_payload_range(tmp, resp.len, &payload_offset, &payload_len)) {
            Serial.println("[HTTP] gzip header invalid");
            free(tmp);
            return false;
        }
        size_t written = tinfl_decompress_mem_to_mem(
            out, out_len - 1,
            tmp + payload_offset, payload_len,
            TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
        free(tmp);
        if (written == TINFL_DECOMPRESS_MEM_TO_MEM_FAILED) {
            Serial.println("[HTTP] gzip decompress failed");
            out[0] = '\0';
            return false;
        }
        out[written] = '\0';
        Serial.printf("[HTTP] gzip OK: %zu -> %zu bytes\n", payload_len, written);
    } else {
        size_t copy = resp.len < out_len - 1 ? resp.len : out_len - 1;
        memcpy(out, tmp, copy);
        out[copy] = '\0';
        free(tmp);
    }

    return true;
}

static int wmo_to_qweather_icon(int wmo, bool isNight) {
    int icon = 100;
    switch (wmo) {
        case 0:  icon = 100; break;
        case 1:  icon = 802; break;
        case 2:  icon = 802; break;
        case 3:  icon = 802; break;
        case 45: icon = 500; break;
        case 48: icon = 500; break;
        case 51: icon = 300; break;
        case 53: icon = 300; break;
        case 55: icon = 301; break;
        case 56: icon = 300; break;
        case 57: icon = 302; break;
        case 61: icon = 300; break;
        case 63: icon = 301; break;
        case 65: icon = 302; break;
        case 66: icon = 310; break;
        case 67: icon = 311; break;
        case 71: icon = 400; break;
        case 73: icon = 401; break;
        case 75: icon = 402; break;
        case 77: icon = 403; break;
        case 80: icon = 312; break;
        case 81: icon = 313; break;
        case 82: icon = 314; break;
        case 85: icon = 408; break;
        case 86: icon = 409; break;
        case 95: icon = 316; break;
        case 96: icon = 317; break;
        case 99: icon = 318; break;
        default: icon = 100; break;
    }
    if (isNight) {
        if (icon >= 100 && icon <= 104) icon = 150 + (icon - 100);
    }
    return icon;
}

static const char* qweather_desc(int icon) {
    if (icon >= 100 && icon <= 104) return "晴";
    if (icon >= 150 && icon <= 153) return "晴";
    if (icon >= 300 && icon <= 304) return "小雨";
    if (icon >= 305 && icon <= 307) return "中雨";
    if (icon >= 308 && icon <= 310) return "大雨";
    if (icon >= 311 && icon <= 314) return "阵雨";
    if (icon >= 315 && icon <= 318) return "雷阵雨";
    if (icon >= 400 && icon <= 404) return "小雪";
    if (icon >= 405 && icon <= 407) return "中雪";
    if (icon >= 408 && icon <= 410) return "阵雪";
    if (icon >= 500 && icon <= 505) return "雾";
    if (icon >= 800 && icon <= 801) return "多云";
    if (icon >= 802 && icon <= 804) return "阴";
    if (icon >= 805 && icon <= 807) return "多云";
    return "多云";
}

static bool fetch_open_meteo(DataContext& ctx, DeviceConfig& cfg) {
    float lat = cfg.latitude;
    float lon = cfg.longitude;
    if (lat == 0.0f && lon == 0.0f && cfg.location[0]) {
        lat = 39.9042f;
        lon = 116.4074f;
    }
    if (lat == 0.0f && lon == 0.0f) {
        Serial.println("[Weather] No lat/lon, skip Open-Meteo");
        return false;
    }

    HttpTextWorkspace* ws = http_text_workspace();
    if (!ws) return false;
    snprintf(ws->url, sizeof(ws->url),
        "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m,relative_humidity_2m,weather_code,is_day&daily=temperature_2m_max,temperature_2m_min&timezone=Asia%%2FShanghai",
        lat, lon);

    Serial.printf("[Weather] Open-Meteo GET\n");

    if (!http_get_text(ws->url, ws->payload, sizeof(ws->payload))) {
        Serial.println("[Weather] Open-Meteo HTTP failed");
        return false;
    }

    ArduinoJson::DynamicJsonDocument doc(512);
    DeserializationError err = deserializeJson(doc, ws->payload);
    if (err) {
        Serial.printf("[Weather] Open-Meteo JSON error: %s\n", err.c_str());
        Serial.printf("[Weather] payload head: %.100s\n", ws->payload);
        return false;
    }

    JsonObject cur = doc["current"];
    if (cur.isNull()) {
        Serial.println("[Weather] Open-Meteo no current");
        return false;
    }

    float temp = cur["temperature_2m"] | 0.0f;
    float humid = cur["relative_humidity_2m"] | 0.0f;
    int wmo = cur["weather_code"] | 0;
    bool isNight = cur["is_day"].as<int>() == 0;

    int icon = wmo_to_qweather_icon(wmo, isNight);

    ctx.weatherTemp = temp;
    ctx.weatherHumidity = humid;
    snprintf(ctx.weatherIcon, sizeof(ctx.weatherIcon), "%d", icon);
    snprintf(ctx.weatherDesc, sizeof(ctx.weatherDesc), "%s", qweather_desc(icon));

    JsonObject daily = doc["daily"];
    if (!daily.isNull()) {
        JsonArray maxArr = daily["temperature_2m_max"];
        JsonArray minArr = daily["temperature_2m_min"];
        if (maxArr.size() > 0) ctx.weatherTempMax = maxArr[0].as<float>();
        if (minArr.size() > 0) ctx.weatherTempMin = minArr[0].as<float>();
    }

    if (cfg.location[0]) {
        snprintf(ctx.weatherCity, sizeof(ctx.weatherCity), "%s", cfg.location);
    } else {
        snprintf(ctx.weatherCity, sizeof(ctx.weatherCity), "%.1f,%.1f", lat, lon);
    }

    ctx.weatherValid = true;
    ctx.weatherVersion++;
    Serial.printf("[Weather] OK: src=open-meteo temp=%.1fC icon=%d desc=%s city=%s\n",
        ctx.weatherTemp, icon, ctx.weatherDesc, ctx.weatherCity);
    return true;
}

static bool fetch_qweather(DataContext& ctx, DeviceConfig& cfg) {
    if (strlen(cfg.qweatherHost) == 0 || strlen(cfg.qweatherKey) == 0) {
        Serial.println("[Weather] QWeather missing host or key, skip");
        return false;
    }

    HttpTextWorkspace* ws = http_text_workspace();
    if (!ws) return false;
    if (cfg.locationId[0]) {
        snprintf(ws->url, sizeof(ws->url),
            "https://%s/v7/weather/now?location=%s&key=%s",
            cfg.qweatherHost, cfg.locationId, cfg.qweatherKey);
    } else if (cfg.latitude != 0.0f || cfg.longitude != 0.0f) {
        snprintf(ws->url, sizeof(ws->url),
            "https://%s/v7/weather/now?location=%.4f,%.4f&key=%s",
            cfg.qweatherHost, cfg.latitude, cfg.longitude, cfg.qweatherKey);
    } else {
        snprintf(ws->url, sizeof(ws->url),
            "https://%s/v7/weather/now?location=%s&key=%s",
            cfg.qweatherHost, kCityCode, cfg.qweatherKey);
    }

    Serial.printf("[Weather] QWeather GET https://%s\n", cfg.qweatherHost);

    if (!http_get_text(ws->url, ws->payload, sizeof(ws->payload))) {
        Serial.println("[Weather] QWeather HTTP failed");
        return false;
    }

    ArduinoJson::DynamicJsonDocument doc(2048);
    DeserializationError err = deserializeJson(doc, ws->payload);
    if (err) {
        Serial.printf("[Weather] QWeather JSON error: %s\n", err.c_str());
        Serial.printf("[Weather] payload head: %.100s\n", ws->payload);
        return false;
    }

    const char* code = doc["code"];
    if (!code || strcmp(code, "200") != 0) {
        Serial.printf("[Weather] QWeather code=%s\n", code ? code : "null");
        return false;
    }

    JsonObject now = doc["now"];
    if (now.isNull()) {
        Serial.println("[Weather] QWeather no now");
        return false;
    }

    const char* icon = now["icon"];
    const char* desc = now["text"];
    float temp = now["temp"].as<float>();
    float humid = now["humidity"].as<float>();

    if (icon) snprintf(ctx.weatherIcon, sizeof(ctx.weatherIcon), "%s", icon);
    if (desc) snprintf(ctx.weatherDesc, sizeof(ctx.weatherDesc), "%s", desc);
    ctx.weatherTemp = temp;
    ctx.weatherHumidity = humid;

    if (cfg.location[0]) {
        snprintf(ctx.weatherCity, sizeof(ctx.weatherCity), "%s", cfg.location);
    }

    ctx.weatherValid = true;
    ctx.weatherVersion++;

    auto build_qw_url = [&](char* out, size_t out_size, const char* endpoint) {
        if (cfg.locationId[0]) {
            snprintf(out, out_size, "https://%s%s?location=%s&key=%s",
                cfg.qweatherHost, endpoint, cfg.locationId, cfg.qweatherKey);
        } else if (cfg.latitude != 0.0f || cfg.longitude != 0.0f) {
            snprintf(out, out_size, "https://%s%s?location=%.4f,%.4f&key=%s",
                cfg.qweatherHost, endpoint, cfg.latitude, cfg.longitude, cfg.qweatherKey);
        } else {
            snprintf(out, out_size, "https://%s%s?location=%s&key=%s",
                cfg.qweatherHost, endpoint, kCityCode, cfg.qweatherKey);
        }
    };

    // 7d forecast
    {
        build_qw_url(ws->url, sizeof(ws->url), "/v7/weather/7d");
        if (http_get_text(ws->url, ws->payload, sizeof(ws->payload))) {
    ArduinoJson::DynamicJsonDocument doc7(8192);
            DeserializationError derr = deserializeJson(doc7, ws->payload);
            if (!derr) {
                JsonArray daily = doc7["daily"];
                int n = daily.isNull() ? 0 : daily.size();
                int filled = 0;
                for (int i = 0; i < n && i < (int)ctx.kForecastDays; i++) {
                    ctx.forecast[i].valid = true;
                    const char* d = daily[i]["fxDate"];
                    if (d) snprintf(ctx.forecast[i].date, sizeof(ctx.forecast[i].date), "%s", d);
                    const char* icon = daily[i]["iconDay"];
                    if (icon) snprintf(ctx.forecast[i].icon, sizeof(ctx.forecast[i].icon), "%s", icon);
                    const char* text = daily[i]["textDay"];
                    if (text) snprintf(ctx.forecast[i].desc, sizeof(ctx.forecast[i].desc), "%s", text);
                    ctx.forecast[i].tempMax = daily[i]["tempMax"].as<float>();
                    ctx.forecast[i].tempMin = daily[i]["tempMin"].as<float>();
                    const char* sr = daily[i]["sunrise"];
                    const char* ss = daily[i]["sunset"];
                    Serial.printf("[Weather] day %d: date=%s icon=%s text=%s sr_raw=%s ss_raw=%s\n",
                        i, d ? d : "?", icon ? icon : "?", text ? text : "?",
                        sr ? sr : "null", ss ? ss : "null");
                    if (sr) {
                        int h = 0, m = 0;
                        const char* p = sr;
                        if (strlen(sr) >= 16 && sr[10] == 'T') p = sr + 11;
                        if (sscanf(p, "%d:%d", &h, &m) == 2) {
                            snprintf(ctx.forecast[i].sunrise, sizeof(ctx.forecast[i].sunrise), "%02d:%02d", h, m);
                            Serial.printf("[Weather] day %d sunrise parsed=%s\n", i, ctx.forecast[i].sunrise);
                        } else {
                            Serial.printf("[Weather] day %d sunrise parse FAILED from '%s'\n", i, sr);
                        }
                    }
                    if (ss) {
                        int h = 0, m = 0;
                        const char* p = ss;
                        if (strlen(ss) >= 16 && ss[10] == 'T') p = ss + 11;
                        if (sscanf(p, "%d:%d", &h, &m) == 2) {
                            snprintf(ctx.forecast[i].sunset, sizeof(ctx.forecast[i].sunset), "%02d:%02d", h, m);
                        }
                    }
                    const char* wd = daily[i]["windDirDay"];
                    if (wd) snprintf(ctx.forecast[i].windDir, sizeof(ctx.forecast[i].windDir), "%s", wd);
                    const char* wind_scale = daily[i]["windScaleDay"];
                    if (wind_scale) snprintf(ctx.forecast[i].windScale, sizeof(ctx.forecast[i].windScale), "%s", wind_scale);
                    ctx.forecast[i].humidity = daily[i]["humidity"].as<int>();
                    if (ctx.forecast[i].humidity == 0 && i == 0)
                        ctx.forecast[i].humidity = (int)ctx.weatherHumidity;
                    if (i == 0) {
                        ctx.weatherTempMax = ctx.forecast[0].tempMax;
                        ctx.weatherTempMin = ctx.forecast[0].tempMin;
                    }
                    filled++;
                }
                Serial.printf("[Weather] 7d OK: %d days, today max=%.1f min=%.1f\n",
                    filled, ctx.weatherTempMax, ctx.weatherTempMin);
            }
        }
    }

    // Air quality: /airquality/v1/current/{lat}/{lon} + key param
    {
        snprintf(ws->url, sizeof(ws->url),
            "https://%s/airquality/v1/current/%.4f/%.4f?lang=zh&key=%s",
            cfg.qweatherHost, cfg.latitude, cfg.longitude, cfg.qweatherKey);
        Serial.printf("[Weather] air url: %s\n", ws->url);
        if (http_get_text(ws->url, ws->payload, sizeof(ws->payload))) {
    ArduinoJson::DynamicJsonDocument docAir(4096);
            DeserializationError derr = deserializeJson(docAir, ws->payload);
            if (!derr) {
                JsonArray indexes = docAir["indexes"];
                if (!indexes.isNull() && indexes.size() > 0) {
                    JsonObject idx = indexes[0];
                    ctx.air.valid = true;
                    const char* aqi = idx["aqiDisplay"];
                    if (!aqi || !aqi[0]) {
                        float f = idx["aqi"].as<float>();
                        if (f > 0) snprintf(ctx.air.aqi, sizeof(ctx.air.aqi), "%.0f", f);
                    } else {
                        snprintf(ctx.air.aqi, sizeof(ctx.air.aqi), "%s", aqi);
                    }
                    const char* cat = idx["category"];
                    if (cat && cat[0]) snprintf(ctx.air.category, sizeof(ctx.air.category), "%s", cat);
                    Serial.printf("[Weather] air OK: aqi=%s cat=%s (code=%s)\n",
                        ctx.air.aqi, ctx.air.category,
                        idx["code"] | "unknown");
                } else {
                    Serial.printf("[Weather] air no indexes resp=%.200s\n", ws->payload);
                }
            } else {
                Serial.printf("[Weather] air json error: %s\n", derr.c_str());
            }
        } else {
            Serial.printf("[Weather] air HTTP failed\n");
        }
    }

    // Weather warnings: NEW /weatheralert/v1/current/{lat}/{lon}
    {
        snprintf(ws->url, sizeof(ws->url),
            "https://%s/weatheralert/v1/current/%.4f/%.4f?key=%s",
            cfg.qweatherHost, cfg.latitude, cfg.longitude, cfg.qweatherKey);
        Serial.printf("[Weather] alert url: %s\n", ws->url);
        if (http_get_text(ws->url, ws->payload, sizeof(ws->payload))) {
    ArduinoJson::DynamicJsonDocument docWarn(8192);
            DeserializationError derr = deserializeJson(docWarn, ws->payload);
            if (!derr) {
                JsonArray alerts = docWarn["alerts"];
                int n = alerts.isNull() ? 0 : alerts.size();
                if (n > 0) {
                    ctx.alert.active = true;
                    ctx.alert.count = (n > ctx.kMaxAlerts) ? ctx.kMaxAlerts : n;
                    for (int i = 0; i < ctx.alert.count; i++) {
                        const char* hl = alerts[i]["headline"];
                        if (hl) snprintf(ctx.alert.titles[i], ctx.kAlertTitleLen, "%s", hl);
                    }
                    Serial.printf("[Weather] alert: %d active\n", ctx.alert.count);
                } else {
                    Serial.println("[Weather] alert zero results");
                }
            } else {
                Serial.printf("[Weather] alert json error: %s\n", derr.c_str());
            }
        } else {
            Serial.println("[Weather] alert HTTP failed");
        }
    }

    // Sunrise/Sunset: /v7/astronomy/sun — separate API!
    {
        char today[16];
        snprintf(today, sizeof(today), "%04d%02d%02d",
            ctx.local.tm_year + 1900, ctx.local.tm_mon + 1, ctx.local.tm_mday);
        if (cfg.locationId[0]) {
            snprintf(ws->url, sizeof(ws->url),
                "https://%s/v7/astronomy/sun?location=%s&key=%s&date=%s",
                cfg.qweatherHost, cfg.locationId, cfg.qweatherKey, today);
        } else {
            snprintf(ws->url, sizeof(ws->url),
                "https://%s/v7/astronomy/sun?location=%.4f,%.4f&key=%s&date=%s",
                cfg.qweatherHost, cfg.latitude, cfg.longitude, cfg.qweatherKey, today);
        }
        Serial.printf("[Weather] sun url: %s\n", ws->url);
        if (http_get_text(ws->url, ws->payload, sizeof(ws->payload))) {
    ArduinoJson::DynamicJsonDocument docSun(512);
            DeserializationError derr = deserializeJson(docSun, ws->payload);
            if (!derr) {
                const char* code = docSun["code"];
                if (code && strcmp(code, "200") == 0) {
                    const char* sr_raw = docSun["sunrise"];
                    const char* ss_raw = docSun["sunset"];
                    // Format: "2026-12-16T06:58+08:00" → extract "06:58"
                    if (sr_raw && sr_raw[0]) {
                        const char* t = strchr(sr_raw, 'T');
                        if (t) {
                            snprintf(ctx.sunrise, sizeof(ctx.sunrise), "%.5s", t + 1);
                        }
                    }
                    if (ss_raw && ss_raw[0]) {
                        const char* t = strchr(ss_raw, 'T');
                        if (t) {
                            snprintf(ctx.sunset, sizeof(ctx.sunset), "%.5s", t + 1);
                        }
                    }
                    Serial.printf("[Weather] sun OK: sr=%s ss=%s (raw sr=%.30s)\n",
                        ctx.sunrise, ctx.sunset, sr_raw ? sr_raw : "null");
                } else {
                    Serial.printf("[Weather] sun code=%s\n", code ? code : "null");
                }
            } else {
                Serial.printf("[Weather] sun json error: %s\n", derr.c_str());
            }
        } else {
            Serial.println("[Weather] sun HTTP failed");
        }
    }

    Serial.printf("[Weather] OK: src=qweather temp=%.1fC icon=%s desc=%s city=%s\n",
        ctx.weatherTemp, ctx.weatherIcon, ctx.weatherDesc, ctx.weatherCity);
    return true;
}

bool LocalProvider::fetch(DataContext& ctx) {
    return true;
}

void LocalProvider::setTimeSource(time_t epoch, struct tm local) {
    (void)epoch; (void)local;
}
void LocalProvider::setSensor(float temp, float humid, float battVolt, uint8_t battLevel) {
    (void)temp; (void)humid; (void)battVolt; (void)battLevel;
}
void LocalProvider::setWiFi(int rssi, bool usbPower) {
    (void)rssi; (void)usbPower;
}

static bool fetch_tianapi_almanac(DataContext& ctx, DeviceConfig& cfg) {
    if (strlen(cfg.almanacKey) == 0) {
        return false;
    }

    char date_str[16];
    snprintf(date_str, sizeof(date_str), "%04d-%02d-%02d",
        ctx.local.tm_year + 1900, ctx.local.tm_mon + 1, ctx.local.tm_mday);

    if (ctx.almanacValid && strcmp(ctx.almanacDate, date_str) == 0) {
        return true;
    }

    static uint32_t s_lastFailMs = 0;
    static constexpr uint32_t kFailCooldownMs = 2UL * 60 * 60 * 1000;
    uint32_t nowMs = millis();
    if (s_lastFailMs != 0 && (nowMs - s_lastFailMs) < kFailCooldownMs) {
        uint32_t remainMin = (kFailCooldownMs - (nowMs - s_lastFailMs)) / 60000;
        Serial.printf("[Almanac] cooldown: skip, remain=%dmin\n", remainMin);
        return ctx.almanacValid;
    }

    Serial.printf("[Almanac] GET date=%s (last_valid=%s)\n",
        date_str, ctx.almanacDate[0] ? ctx.almanacDate : "none");

    HttpTextWorkspace* ws = http_text_workspace();
    if (!ws) return false;
    snprintf(ws->url, sizeof(ws->url),
        "https://apis.tianapi.com/lunar/index?key=%s&date=%s",
        cfg.almanacKey, date_str);

    if (!http_get_text(ws->url, ws->payload, sizeof(ws->payload))) {
        Serial.println("[Almanac] HTTP failed, cooldown 2h");
        s_lastFailMs = nowMs;
        return false;
    }

    ArduinoJson::DynamicJsonDocument doc(2048);
    auto err = ArduinoJson::deserializeJson(doc, ws->payload);
    if (err) {
        Serial.printf("[Almanac] JSON error: %s, cooldown 2h\n", err.c_str());
        s_lastFailMs = nowMs;
        return false;
    }

    int code = doc["code"] | 0;
    if (code != 200) {
        Serial.printf("[Almanac] tianapi code=%d msg=%s, cooldown 2h\n",
            code, doc["msg"] | "unknown");
        s_lastFailMs = nowMs;
        return false;
    }

    auto r = doc["result"];
    if (r.isNull()) {
        Serial.println("[Almanac] no result object, cooldown 2h");
        s_lastFailMs = nowMs;
        return false;
    }

    snprintf(ctx.almanacDate, sizeof(ctx.almanacDate), "%s", date_str);

#define TRY_FIELD(dst, src, key) do { \
    const char* v = src[key] | ""; \
    if (strlen(v) == 0) v = src[key ## _cn] | ""; \
    snprintf(dst, sizeof(dst), "%s", v); \
} while(0)

    snprintf(ctx.almanacYi, sizeof(ctx.almanacYi), "%s", r["fitness"] | r["yi"] | "");
    snprintf(ctx.almanacJi, sizeof(ctx.almanacJi), "%s", r["taboo"] | r["ji"] | "");
    snprintf(ctx.almanacChong, sizeof(ctx.almanacChong), "%s", r["chongsha"] | r["chong"] | "");
    snprintf(ctx.almanacSha, sizeof(ctx.almanacSha), "%s", r["suisha"] | r["sha"] | "");
    snprintf(ctx.almanacShenwei, sizeof(ctx.almanacShenwei), "%s", r["shenwei"] | "");
    snprintf(ctx.almanacXingsu, sizeof(ctx.almanacXingsu), "%s", r["xingsu"] | r["xingxiu"] | "");
    snprintf(ctx.almanacJianshen, sizeof(ctx.almanacJianshen), "%s", r["jianshen"] | "");
    snprintf(ctx.almanacPengzu, sizeof(ctx.almanacPengzu), "%s", r["pengzu"] | "");
    snprintf(ctx.almanacGanzhiDay, sizeof(ctx.almanacGanzhiDay), "%s", r["tiangandizhiday"] | "");
    snprintf(ctx.almanacGanzhiYear, sizeof(ctx.almanacGanzhiYear), "%s", r["tiangandizhiyear"] | "");
    snprintf(ctx.almanacGanzhiMonth, sizeof(ctx.almanacGanzhiMonth), "%s", r["tiangandizhimonth"] | "");
    snprintf(ctx.almanacShengxiao, sizeof(ctx.almanacShengxiao), "%s", r["shengxiao"] | "");
    snprintf(ctx.almanacLunarMonth, sizeof(ctx.almanacLunarMonth), "%s", r["lubarmonth"] | "");
    snprintf(ctx.almanacLunarMonthAlt, sizeof(ctx.almanacLunarMonthAlt), "%s", r["lmonthname"] | "");
    snprintf(ctx.almanacLunarDay, sizeof(ctx.almanacLunarDay), "%s", r["lunarday"] | "");
    snprintf(ctx.almanacWuxingNaDay, sizeof(ctx.almanacWuxingNaDay), "%s", r["Wuxingnaday"] | r["wuxingnaday"] | r["wuxingjiazi"] | "");
    snprintf(ctx.almanacTaishen, sizeof(ctx.almanacTaishen), "%s", r["taishen"] | "");
    snprintf(ctx.almanacFestival, sizeof(ctx.almanacFestival), "%s", r["festival"] | "");
    snprintf(ctx.almanacLunarFestival, sizeof(ctx.almanacLunarFestival), "%s", r["lunar_festival"] | "");
    snprintf(ctx.almanacJieqi, sizeof(ctx.almanacJieqi), "%s", r["jieqi"] | "");
    snprintf(ctx.almanacConstellation, sizeof(ctx.almanacConstellation), "%s", r["xingwest"] | r["constellation"] | "");

#undef TRY_FIELD

    ctx.almanacValid = true;
    ctx.almanacVersion++;
    s_lastFailMs = 0;
    Serial.printf("[Almanac] OK: ganzhiDay=[%s] wuxingNaDay=[%s] shenwei=[%s]\n",
        ctx.almanacGanzhiDay, ctx.almanacWuxingNaDay, ctx.almanacShenwei);
    Serial.printf("[Almanac] OK2: yi=[%s] ji=[%s] lmonthAlt=[%s] taishen=[%s]\n",
        ctx.almanacYi, ctx.almanacJi, ctx.almanacLunarMonthAlt, ctx.almanacTaishen);
    return true;
}
bool http_get_json(const char *url, ArduinoJson::DynamicJsonDocument& doc) {
    NetLock::Guard net_guard;
    size_t buf_cap = 65536;
    uint8_t *tmp = (uint8_t *)heap_caps_malloc(buf_cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!tmp) { Serial.println("[Syno] buf alloc failed"); return false; }

    esp_http_client_config_t config = {};
    config.url = url;
    config.event_handler = _http_event_handler;
    config.timeout_ms = 8000;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    HttpResponseData resp = {tmp, 0, buf_cap};
    config.user_data = &resp;

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) { free(tmp); return false; }

    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK || status != 200) {
        Serial.printf("[Syno] HTTP err=%d status=%d url=%s\n", err, status, url);
        free(tmp); return false;
    }

    if (resp.len < buf_cap) tmp[resp.len] = '\0';
    Serial.printf("[Syno] JSON parse: doc_cap=%zu resp.len=%zu url=%s\\n", doc.capacity(), resp.len, url);
    auto jerr = ArduinoJson::deserializeJson(doc, (const char*)tmp, resp.len);
    free(tmp);

    if (jerr) {
        Serial.printf("[Syno] JSON parse err=%s\n", jerr.c_str());
        return false;
    }
    return true;
}

static bool fetch_synology(DataContext& ctx, DeviceConfig& cfg) {
    ctx.nas.valid = false;
    ctx.nas.dockerValid = false;

    if (strlen(cfg.synoHost) == 0 || strlen(cfg.synoUser) == 0 || strlen(cfg.synoPasswd) == 0) {
        Serial.println("[Syno] not configured, skip");
        return false;
    }

    char base[128];
    snprintf(base, sizeof(base), "%s://%s:%u/webapi",
        cfg.synoUseHTTPS ? "https" : "http",
        cfg.synoHost, cfg.synoPort);

    char url[512];
    bool ok;

    // Step 1: query.cgi — 拿 path / maxVersion
    Serial.println("[Syno] Step1: query.cgi API info");
    snprintf(url, sizeof(url), "%s/query.cgi?api=SYNO.API.Info&method=query&version=1&query=SYNO.API.Auth,SYNO.Core.System,SYNO.Core.System.Utilization,SYNO.Storage.CGI.Storage", base);

    ArduinoJson::DynamicJsonDocument api_info(2048);
    ok = http_get_json(url, api_info);
    if (!ok) return false;

    const char *auth_path = "entry.cgi";
    int auth_max_ver = 7;
    const char *sys_path = "entry.cgi";
    int sys_max_ver = 3;
    const char *util_path = "entry.cgi";
    int util_max_ver = 1;
    const char *stor_path = "entry.cgi";
    int stor_max_ver = 1;

    if (api_info["data"].is<ArduinoJson::JsonObject>()) {
        auto data = api_info["data"];
        if (data.containsKey("SYNO.API.Auth")) {
            auth_path = data["SYNO.API.Auth"]["path"] | "entry.cgi";
            auth_max_ver = data["SYNO.API.Auth"]["maxVersion"] | 7;
        }
        if (data.containsKey("SYNO.Core.System")) {
            sys_path = data["SYNO.Core.System"]["path"] | "entry.cgi";
            sys_max_ver = data["SYNO.Core.System"]["maxVersion"] | 3;
        }
        if (data.containsKey("SYNO.Core.System.Utilization")) {
            util_path = data["SYNO.Core.System.Utilization"]["path"] | "entry.cgi";
            util_max_ver = data["SYNO.Core.System.Utilization"]["maxVersion"] | 1;
        }
        if (data.containsKey("SYNO.Storage.CGI.Storage")) {
            stor_path = data["SYNO.Storage.CGI.Storage"]["path"] | "entry.cgi";
            stor_max_ver = data["SYNO.Storage.CGI.Storage"]["maxVersion"] | 1;
        }
    }
    Serial.printf("[Syno] paths: auth=%s v%d sys=%s v%d util=%s v%d stor=%s v%d\n",
        auth_path, auth_max_ver, sys_path, sys_max_ver, util_path, util_max_ver, stor_path, stor_max_ver);

    // Step 2: login — enable_syno_token=yes
    Serial.println("[Syno] Step2: login");
    snprintf(url, sizeof(url),
        "%s/%s?api=SYNO.API.Auth&method=login&version=%d&account=%s&passwd=%s&session=DSM&format=sid&enable_syno_token=yes",
        base, auth_path, auth_max_ver, cfg.synoUser, cfg.synoPasswd);

    ArduinoJson::DynamicJsonDocument login_doc(512);
    ok = http_get_json(url, login_doc);
    if (!ok || !login_doc["success"].as<bool>()) {
        int code = login_doc["error"]["code"] | -1;
        Serial.printf("[Syno] login failed code=%d\n", code);
        return false;
    }
    const char *sid = login_doc["data"]["sid"] | "";
    const char *syno_token = login_doc["data"]["synotoken"] | "";
    Serial.printf("[Syno] login OK sid_len=%u token_len=%u\n", (unsigned)strlen(sid), (unsigned)strlen(syno_token));

    // 构造后续请求公共前缀
    char params[256];
    snprintf(params, sizeof(params), "_sid=%s", sid);
    if (strlen(syno_token) > 0) {
        strcat(params, "&SynoToken=");
        strncat(params, syno_token, sizeof(params) - strlen(params) - 1);
    }

    // Step 3: System.info — 型号/固件/温度/uptime
    Serial.println("[Syno] Step3: System.info");
    snprintf(url, sizeof(url), "%s/%s?api=SYNO.Core.System&method=info&version=%d&%s", base, sys_path, sys_max_ver, params);
    ArduinoJson::DynamicJsonDocument sys_doc(2048);
    ok = http_get_json(url, sys_doc);
    if (ok && sys_doc["success"].as<bool>()) {
        auto data = sys_doc["data"];
        strlcpy(ctx.nas.model, data["model"] | "", sizeof(ctx.nas.model));
        strlcpy(ctx.nas.firmware, data["firmware_ver"] | "", sizeof(ctx.nas.firmware));

        const char *uptime_str = data["up_time"] | "";
        int hh=0, mm=0, ss=0;
        if (sscanf(uptime_str, "%d:%d:%d", &hh, &mm, &ss) == 3) {
            ctx.nas.upTimeSec = (uint32_t)hh * 3600 + mm * 60 + ss;
        }

        ctx.nas.sysTemp = data["sys_temp"] | -1;

        Serial.printf("[Syno] System: model=%s firmware=%s up=%us sysTemp=%dC\n",
            ctx.nas.model, ctx.nas.firmware, ctx.nas.upTimeSec, ctx.nas.sysTemp);
    } else {
        Serial.println("[Syno] System.info failed");
    }

    // Step 4: Utilization.get — CPU/MEM/NET
    Serial.println("[Syno] Step4: Utilization.get");
    snprintf(url, sizeof(url), "%s/%s?api=SYNO.Core.System.Utilization&method=get&version=%d&%s", base, util_path, util_max_ver, params);
    ArduinoJson::DynamicJsonDocument util_doc(8192);
    ok = http_get_json(url, util_doc);
    if (ok && util_doc["success"].as<bool>()) {
        auto data = util_doc["data"];
        float user_load = data["cpu"]["user_load"] | 0;
        float sys_load = data["cpu"]["system_load"] | 0;
        float other_load = data["cpu"]["other_load"] | 0;
        ctx.nas.cpuUsage = user_load + sys_load + other_load;

        ctx.nas.memUsage = data["memory"]["real_usage"] | 0;

        auto nets = data["network"].as<ArduinoJson::JsonArray>();
        for (auto n : nets) {
            const char *dev = n["device"] | "";
            if (strcmp(dev, "total") == 0) {
                ctx.nas.netRxBps = n["rx"] | 0;
                ctx.nas.netTxBps = n["tx"] | 0;
                break;
            }
        }

        Serial.printf("[Syno] Util: cpu=%.1f%% mem=%.1f%% rx=%.0f tx=%.0f B/s\n",
            ctx.nas.cpuUsage, ctx.nas.memUsage, ctx.nas.netRxBps, ctx.nas.netTxBps);
    } else {
        Serial.println("[Syno] Utilization.get failed");
    }

    // Step 5: Storage.load_info — disks + volumes
    Serial.println("[Syno] Step5: Storage.load_info");
    snprintf(url, sizeof(url), "%s/%s?api=SYNO.Storage.CGI.Storage&method=load_info&version=%d&%s", base, stor_path, stor_max_ver, params);
    ArduinoJson::DynamicJsonDocument stor_doc(32768);
    ok = http_get_json(url, stor_doc);
    if (ok && stor_doc["success"].as<bool>()) {
        auto data = stor_doc["data"];

        auto disks = data["disks"].as<ArduinoJson::JsonArray>();
        int dc = 0;
        for (auto d : disks) {
            if (dc >= DataContext::kMaxNasDisks) break;
            auto& disk = ctx.nas.disks[dc];
            strlcpy(disk.name, d["name"] | "", sizeof(disk.name));
            const char *vendor = d["vendor"] | "";
            auto st_v = d["size_total"];
            uint64_t size_total = st_v.is<const char*>()
                ? strtoull(st_v.as<const char*>(), NULL, 10)
                : (uint64_t)st_v.as<unsigned long long>();
            float size_gb = (float)size_total / (1024.0f * 1024.0f * 1024.0f);
            disk.sizeGB = size_gb;

            const char *brand = "??";
            if (strstr(vendor, "WDC")) brand = "WD";
            else if (strstr(vendor, "Seagate")) brand = "ST";
            else if (strstr(vendor, "TOSHIBA")) brand = "TOS";
            else if (strstr(vendor, "Samsung")) brand = "SS";
            else if (strlen(vendor) > 0) brand = vendor;

            int size_tb = (int)(size_gb / 1024.0f + 0.5f);
            int size_final = size_tb >= 1 ? size_tb : (int)(size_gb + 0.5f);
            const char *unit = size_tb >= 1 ? "TB" : "GB";
            snprintf(disk.model_short, sizeof(disk.model_short), "%s%d%s", brand, size_final, unit);

            strlcpy(disk.vendor, vendor, sizeof(disk.vendor));
            disk.temp = d["temp"] | -1;
            strlcpy(disk.status, d["status"] | "", sizeof(disk.status));
            strlcpy(disk.smart, d["smart_status"] | "", sizeof(disk.smart));
            dc++;
            Serial.printf("[Syno] disk[%d]: %s %s %.1fGB %dC %s/%s\n",
                dc-1, disk.name, disk.model_short, disk.sizeGB, disk.temp, disk.status, disk.smart);
        }
        ctx.nas.diskCount = dc;

        auto vols = data["volumes"].as<ArduinoJson::JsonArray>();
        int vc = 0;
        for (auto v : vols) {
            if (vc >= DataContext::kMaxNasVols) break;
            auto& vol = ctx.nas.volumes[vc];
            strlcpy(vol.id, v["id"] | "", sizeof(vol.id));
            strlcpy(vol.path, v["vol_path"] | "", sizeof(vol.path));
            strlcpy(vol.status, v["status"] | "", sizeof(vol.status));

            auto size = v["size"];
            auto t_v = size["total"];
            auto u_v = size["used"];
            uint64_t total = t_v.is<const char*>()
                ? strtoull(t_v.as<const char*>(), NULL, 10)
                : (uint64_t)t_v.as<unsigned long long>();
            uint64_t used  = u_v.is<const char*>()
                ? strtoull(u_v.as<const char*>(), NULL, 10)
                : (uint64_t)u_v.as<unsigned long long>();
            vol.totalGB = (float)total / (1024.0f * 1024.0f * 1024.0f);
            vol.usedGB  = (float)used  / (1024.0f * 1024.0f * 1024.0f);
            vol.usedPct = total > 0 ? (float)used / (float)total * 100.0f : 0;

            Serial.printf("[Syno] vol[%d]: %s %s %.1f/%.1fGB %.0f%% %s\n",
                vc, vol.id, vol.path, vol.usedGB, vol.totalGB, vol.usedPct, vol.status);
            vc++;
        }
        ctx.nas.volCount = vc;
    } else {
        Serial.println("[Syno] Storage.load_info failed");
    }

    // Step 6: docker-socket-proxy (optional)
    if (cfg.synoDockerPort > 0 && strlen(cfg.synoHost) > 0) {
        Serial.println("[Syno] Step6: docker-socket-proxy");
        char docker_url[256];
        snprintf(docker_url, sizeof(docker_url), "%s://%s:%u/containers/json?all=1",
            cfg.synoUseHTTPS ? "https" : "http", cfg.synoHost, cfg.synoDockerPort);

    ArduinoJson::DynamicJsonDocument dock_doc(65536);
        ok = http_get_json(docker_url, dock_doc);
        if (ok && dock_doc.is<ArduinoJson::JsonArray>()) {
            ctx.nas.dockerRunning = 0;
            ctx.nas.dockerStopped = 0;
            ctx.nas.dockerError = 0;
            ctx.nas.dockerCreated = 0;
            ctx.nas.dockerTotal = 0;

            for (auto c : dock_doc.as<ArduinoJson::JsonArray>()) {
                ctx.nas.dockerTotal++;
                const char *state = c["State"] | "";
                if (strcmp(state, "running") == 0) ctx.nas.dockerRunning++;
                else if (strcmp(state, "error") == 0 || strcmp(state, "restarting") == 0) ctx.nas.dockerError++;
                else if (strcmp(state, "created") == 0) ctx.nas.dockerCreated++;
                else ctx.nas.dockerStopped++;
            }
            ctx.nas.dockerValid = true;
            Serial.printf("[Syno] docker: total=%d run=%d stop=%d err=%d created=%d\n",
                ctx.nas.dockerTotal, ctx.nas.dockerRunning, ctx.nas.dockerStopped,
                ctx.nas.dockerError, ctx.nas.dockerCreated);
        } else {
            Serial.println("[Syno] docker-socket-proxy failed (non-fatal)");
        }
    }

    ctx.nas.valid = true;
    Serial.println("[Syno] ALL DONE");
    return true;
}

bool ApiProvider::fetch(DataContext& ctx) {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[Weather] WiFi not connected");
        return false;
    }

    Serial.printf("[Weather] src=%s host=%s key_len=%d lat=%.4f lon=%.4f\n",
        config->weatherSource, config->qweatherHost,
        (int)strlen(config->qweatherKey),
        config->latitude, config->longitude);

    bool weather_ok = false;
    if (strcmp(config->weatherSource, "qweather") == 0 &&
        strlen(config->qweatherHost) > 0 && strlen(config->qweatherKey) > 0) {
        weather_ok = fetch_qweather(ctx, *config);
        if (!weather_ok) {
            Serial.println("[Weather] QWeather failed, fallback Open-Meteo");
            weather_ok = fetch_open_meteo(ctx, *config);
        }
    } else {
        weather_ok = fetch_open_meteo(ctx, *config);
    }

    if (strlen(config->almanacKey) > 0) {
        fetch_tianapi_almanac(ctx, *config);
    }

    return weather_ok;
}
