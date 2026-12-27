#include "system_tasks.h"
#include "synology_task.h"
#include "pve_task.h"
#include "pve_client.h"
#include "net_lock.h"
#include "app_event_group.h"

#include "../hal/wifi_mgr.h"
#include "../hal/ntp_clock.h"
#include "../hal/sensor.h"
#include "../hal/power.h"
#include "../hal/pcf85063.h"
#include "../core/data_context.h"
#include "../core/data_provider.h"
#include "../utils/lunar.h"

#include <freertos/task.h>
#include <esp_heap_caps.h>

extern "C" {

static DataContext*  s_ctx    = nullptr;
static DeviceConfig* s_cfg   = nullptr;
static WifiMgr*      s_wifi   = nullptr;
static NtpClock*     s_ntp    = nullptr;
static Sensor*       s_sensor = nullptr;
static Power*        s_power  = nullptr;
static ApiProvider*  s_api    = nullptr;
static Pcf85063*     s_rtc    = nullptr;

static constexpr uint32_t kDataTaskStack    = 4096;
static constexpr uint32_t kWeatherTaskStack = 20480;

static constexpr UBaseType_t kDataTaskPriority    = 3;
static constexpr UBaseType_t kWeatherTaskPriority = 2;

static constexpr BaseType_t kAppTaskCore = 1;

static constexpr uint32_t kDataPeriodMs    = 1000;
static constexpr uint32_t kWeatherMaxRetryDelayMs   = 600000;
static constexpr uint32_t kWeatherIdleWaitMinMs     = 5000;
static constexpr uint32_t kWeatherIdleWaitMaxMs     = 60000;

static void data_task(void*) {
    auto* ctx = s_ctx;
    auto* ntp = s_ntp;
    auto* wifi = s_wifi;
    auto* sensor = s_sensor;
    auto* power = s_power;

    static bool usbLatched = false;
    static int  lastDayKey = -1;

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(kDataPeriodMs));

        ctx->lock();

        ntp->getTime(ctx->local);
        ctx->epoch = ntp->getEpoch();

        int dayKey = (ctx->local.tm_year + 1900) * 10000
                   + (ctx->local.tm_mon + 1) * 100
                   + ctx->local.tm_mday;
        if (lastDayKey > 0 && dayKey != lastDayKey) {
            Serial.printf("[Data] day changed %d -> %d, trigger daily NTP\n", lastDayKey, dayKey);
            app_event_group_set_bits(kNtpDailyBit);
        }
        lastDayKey = dayKey;

        ctx->wifiRSSI = wifi->isConnected() ? wifi->getRSSI() : 0;

        sensor->readTempHumid(ctx->indoorTemp, ctx->indoorHumid);
        ctx->batteryVoltage = sensor->readBatteryVoltage();
        ctx->batteryLevel   = sensor->readBatteryLevel();

        if (ctx->batteryVoltage > 4.02f) usbLatched = true;
        if (ctx->batteryVoltage < 3.85f) usbLatched = false;
        power->setUSBStatus(usbLatched);
        ctx->isUSBPowered = usbLatched;

        LunarDate lunar;
        if (Lunar::solarToLunar(
            ctx->local.tm_year + 1900,
            ctx->local.tm_mon + 1,
            ctx->local.tm_mday,
            lunar)) {
            Lunar::formatLunarStr(lunar, ctx->lunarDate, sizeof(ctx->lunarDate));
            Lunar::formatGanZhiStr(lunar, ctx->lunarGanZhi, sizeof(ctx->lunarGanZhi));
        } else {
            snprintf(ctx->lunarDate, sizeof(ctx->lunarDate), "--");
        }

        ctx->unlock();
    }
}

static void weather_task(void*) {
    auto* ctx  = s_ctx;
    auto* cfg  = s_cfg;
    auto* wifi = s_wifi;
    auto* api  = s_api;
    auto* ntp  = s_ntp;

    static uint32_t lastSuccessMs = 0;
    static uint32_t nextRetryMs = 0;
    static uint32_t consecutiveFailures = 0;
    static bool     forceFetch = true;
    static bool     pendingNtpSync = false;

    uint32_t interval = DeviceConfig::kWeatherRefreshMs;

    for (;;) {
        uint32_t now = millis();
        bool shouldFetch = false;

        if (forceFetch || pendingNtpSync) {
            if (forceFetch) {
                forceFetch = false;
                consecutiveFailures = 0;
                lastSuccessMs = 0;
                shouldFetch = true;
                Serial.println("[Weather] force fetch");
            } else if (pendingNtpSync) {
                shouldFetch = true;
            }
        } else if (!ctx->weatherValid) {
            if (now >= nextRetryMs) shouldFetch = true;
        } else if (now - lastSuccessMs >= interval) {
            shouldFetch = true;
        }

        if (shouldFetch) {
            bool lowBattery = (!ctx->isUSBPowered)
                           && (ctx->batteryVoltage > 0.1f)
                           && (ctx->batteryVoltage < 3.60f);
            if (lowBattery) {
                static uint32_t lastLogMs = 0;
                if (now - lastLogMs > 30000) {
                    Serial.printf("[Weather] Low battery %.2fV, skip fetch\n", ctx->batteryVoltage);
                    lastLogMs = now;
                }
                shouldFetch = false;
            }
        }

        if (shouldFetch) {
            uint32_t freeHeap = ESP.getFreeHeap();
            if (freeHeap < 80 * 1024) {
                static uint32_t lastLogMs = 0;
                if (now - lastLogMs > 30000) {
                    size_t largestInternal = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
                    size_t largestDma = heap_caps_get_largest_free_block(MALLOC_CAP_DMA);
                    Serial.printf("[Weather] Low memory free=%lu largest=%lu dma_largest=%lu, skip fetch\n",
                        (unsigned long)freeHeap,
                        (unsigned long)largestInternal,
                        (unsigned long)largestDma);
                    lastLogMs = now;
                }
                shouldFetch = false;
            }
        }

        if (shouldFetch) {
            if (!wifi->isConnected()) {
                Serial.println("[Weather] WiFi off, connecting...");
                wifi->connect(15000);
            }
            if (wifi->isConnected()) {
                bool ntpSynced = ntp->isSynced();
                if (pendingNtpSync || !ntpSynced) {
                    if (!ntpSynced) Serial.println("[Weather] NTP not synced, forceSync");
                    else           Serial.println("[Weather] running NTP forceSync");
                    if (ntp->forceSync()) {
                        if (s_rtc) s_rtc->syncFromSystem();
                    }
                    pendingNtpSync = false;
                }
                Serial.printf("[Weather] Fetching... internal_free=%lu largest=%lu dma_largest=%lu\n",
                    (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                    (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                    (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
                ctx->lock();
                ntp->getTime(ctx->local);
                bool ok = api->fetch(*ctx);
                ctx->unlock();

                Serial.printf("[Weather] Done: valid=%d temp=%.1f icon=%s desc=%s city=%s\n",
                    ctx->weatherValid, ctx->weatherTemp,
                    ctx->weatherIcon, ctx->weatherDesc, ctx->weatherCity);

                if (ok) {
                    lastSuccessMs = millis();
                    consecutiveFailures = 0;
                    app_event_group_set_bits(kForceRefreshBit);
                } else {
                    consecutiveFailures++;
                    uint32_t delay = 30000;
                    for (uint32_t i = 1; i < consecutiveFailures && delay < kWeatherMaxRetryDelayMs; i++) delay *= 2;
                    if (delay > kWeatherMaxRetryDelayMs) delay = kWeatherMaxRetryDelayMs;
                    nextRetryMs = millis() + delay;
                    Serial.printf("[Weather] Failed (%u), retry in %us\n", consecutiveFailures, delay / 1000);
                }

                ctx->lock();
                bool syno_visible = (app_event_group_wait_bits(kSynoPageVisibleBit, pdFALSE, pdTRUE, 0) & kSynoPageVisibleBit) != 0;
                bool pve_visible = (app_event_group_wait_bits(kPvePageVisibleBit, pdFALSE, pdTRUE, 0) & kPvePageVisibleBit) != 0;
                bool needSyno = !ctx->nas.valid;
                Serial.printf("[Weather] syno_check: visible=%d needSyno=%d valid=%d pve_visible=%d\n",
                    syno_visible, needSyno, ctx->nas.valid, pve_visible);
                ctx->unlock();
                if (needSyno) {
                    Serial.println("[Weather] Doing Syno fetch (no cache yet)...");
                    SynologyTask::refresh_all();
                }
                if (!pve_visible && PveClient::configured(*cfg)) {
                    Serial.println("[Weather] PVE background prefetch...");
                    PveTask::refresh_all();
                }
                if (syno_visible || pve_visible) {
                    Serial.println("[Weather] Monitor page visible, keep WiFi on");
                } else {
                    Serial.println("[Weather] Powering off WiFi");
                    wifi->disconnect();
                }
            } else {
                Serial.println("[Weather] WiFi connect failed, skip fetch");
                consecutiveFailures++;
                uint32_t delay = 30000;
                for (uint32_t i = 1; i < consecutiveFailures && delay < kWeatherMaxRetryDelayMs; i++) delay *= 2;
                if (delay > kWeatherMaxRetryDelayMs) delay = kWeatherMaxRetryDelayMs;
                nextRetryMs = millis() + delay;
            }
        }

        app_event_group_clear_bits(kWifiConnectedBit | kForceRefreshBit);

        uint32_t waitMs;
        if (ctx->weatherValid) {
            waitMs = interval - (millis() - lastSuccessMs);
            if (waitMs > interval) waitMs = interval;
        } else {
            waitMs = (nextRetryMs > millis()) ? (nextRetryMs - millis()) : 1000;
        }
        if (waitMs < kWeatherIdleWaitMinMs) waitMs = kWeatherIdleWaitMinMs;
        if (waitMs > kWeatherIdleWaitMaxMs) waitMs = kWeatherIdleWaitMaxMs;

        EventBits_t bits = app_event_group_wait_bits(
            kWifiConnectedBit | kForceRefreshBit | kNtpDailyBit,
            pdTRUE,
            pdFALSE,
            pdMS_TO_TICKS(waitMs));

        if (bits & kWifiConnectedBit) {
            pendingNtpSync = true;
            forceFetch = true;
        }
        if (bits & kNtpDailyBit) {
            pendingNtpSync = true;
        }
    }
}

}

namespace SystemTasks {

namespace {

struct AppTaskSpec {
    TaskFunction_t task;
    const char*    name;
    uint32_t       stack;
    UBaseType_t    priority;
    BaseType_t     core;
    bool           ok;
};

AppTaskSpec create_app_task(const AppTaskSpec& spec) {
    if (!spec.task || spec.stack == 0) return spec;
    BaseType_t ret = xTaskCreatePinnedToCore(
        spec.task, spec.name, spec.stack, nullptr, spec.priority, nullptr, spec.core);
    if (ret != pdPASS) {
        Serial.printf("[Task] Create failed: %s\n", spec.name);
    }
    AppTaskSpec result = spec;
    result.ok = (ret == pdPASS);
    return result;
}

}

AppTaskStartupResult createAll(SystemDeps& deps) {
    AppTaskStartupResult result = {};

    s_ctx    = deps.ctx;
    s_cfg    = deps.cfg;
    s_wifi   = deps.wifi;
    s_ntp    = deps.ntp;
    s_sensor = deps.sensor;
    s_power  = deps.power;
    s_api    = deps.api;
    s_rtc    = deps.rtc;

    NetLock::init();
    if (!app_event_group_init()) {
        Serial.println("[Task] Event group init failed");
        return result;
    }

    AppTaskSpec dataSpec = { data_task, "data_task", kDataTaskStack, kDataTaskPriority, kAppTaskCore, false };
    AppTaskSpec weatherSpec = { weather_task, "weather_task", kWeatherTaskStack, kWeatherTaskPriority, kAppTaskCore, false };

    for (int attempt = 1; attempt <= 3; attempt++) {
        if (!result.data_ok) {
            auto r = create_app_task(dataSpec);
            if (r.ok) {
                result.data_ok = true;
                Serial.println("[Task] data_task created");
            } else {
                dataSpec = r;
            }
        }
        if (!result.weather_ok) {
            auto r = create_app_task(weatherSpec);
            if (r.ok) {
                result.weather_ok = true;
                Serial.println("[Task] weather_task created");
            } else {
                weatherSpec = r;
            }
        }
        if (result.data_ok && result.weather_ok) break;
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    if (!result.data_ok || !result.weather_ok) {
        Serial.printf("[Task] Some tasks failed: data=%d weather=%d\n",
            result.data_ok, result.weather_ok);
    }

    app_event_group_set_bits(kForceRefreshBit);

    SynologyTask::start(deps);
    PveTask::start(deps);
    return result;
}

}