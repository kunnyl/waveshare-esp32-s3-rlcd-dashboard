#include "pve_task.h"
#include "pve_client.h"
#include "app_event_group.h"
#include "data_context.h"
#include "utils/config_store.h"
#include "hal/wifi_mgr.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>

namespace {

DataContext* s_ctx = nullptr;
DeviceConfig* s_cfg = nullptr;
WifiMgr* s_wifi = nullptr;
SemaphoreHandle_t s_fetch_lock = nullptr;

constexpr uint32_t kVisibleIntervalMs = 15000;
constexpr uint32_t kCheckPeriodMs = 1000;
constexpr uint32_t kRetryMinMs = 30000;
constexpr uint32_t kRetryMaxMs = 300000;

enum class FetchAttempt : uint8_t {
    Ok,
    Failed,
    Skipped,
    NotConfigured,
};

bool ensure_fetch_lock() {
    if (!s_fetch_lock) {
        s_fetch_lock = xSemaphoreCreateMutex();
    }
    return s_fetch_lock != nullptr;
}

bool ensure_wifi() {
    if (!s_wifi) return false;
    if (s_wifi->isConnected()) return true;
    Serial.println("[PVE] WiFi off, connecting...");
    return s_wifi->connect(15000);
}

void mark_failure(bool token_invalid) {
    s_ctx->lock();
    s_ctx->pve.dirty = true;
    s_ctx->pve.lastOk = false;
    s_ctx->pve.tokenInvalid = token_invalid;
    s_ctx->pve.consecutiveFailures++;
    uint32_t failures = s_ctx->pve.consecutiveFailures;
    s_ctx->unlock();
    Serial.printf("[PVE] fetch failed (%s), consecutive=%u\n",
                  token_invalid ? "token-invalid" : "offline",
                  static_cast<unsigned>(failures));
}

FetchAttempt do_fetch() {
    if (!s_ctx || !s_cfg) return FetchAttempt::NotConfigured;
    if (!PveClient::configured(*s_cfg)) return FetchAttempt::NotConfigured;
    if (!ensure_fetch_lock()) return FetchAttempt::Failed;
    if (xSemaphoreTake(s_fetch_lock, 0) != pdTRUE) {
        return FetchAttempt::Skipped;
    }

    if (!ensure_wifi()) {
        mark_failure(false);
        xSemaphoreGive(s_fetch_lock);
        return FetchAttempt::Failed;
    }

    DataContext::PveData parsed = {};
    int http_status = 0;
    PveClient::Result result = PveClient::fetch(*s_cfg, parsed, &http_status);

    if (result == PveClient::Result::Ok) {
        s_ctx->lock();
        s_ctx->pve.data = parsed;
        s_ctx->pve.valid = true;
        s_ctx->pve.dirty = true;
        s_ctx->pve.lastOk = true;
        s_ctx->pve.tokenInvalid = false;
        s_ctx->pve.lastSuccessMs = millis();
        s_ctx->pve.consecutiveFailures = 0;
        s_ctx->unlock();
        Serial.printf("[PVE] fetch ok node=%s cpu=%u%% mem=%u%% rootfs=%u%% guests=%d running=%d stopped=%d\n",
                      parsed.node,
                      static_cast<unsigned>(parsed.cpuPct),
                      static_cast<unsigned>(parsed.memPct),
                      static_cast<unsigned>(parsed.rootfsPct),
                      parsed.guestCount, parsed.runningTotal, parsed.stoppedCount);
        xSemaphoreGive(s_fetch_lock);
        return FetchAttempt::Ok;
    }

    xSemaphoreGive(s_fetch_lock);

    if (result == PveClient::Result::NotConfigured) {
        return FetchAttempt::NotConfigured;
    }
    mark_failure(result == PveClient::Result::TokenInvalid);
    if (result == PveClient::Result::TokenInvalid) {
        Serial.printf("[PVE] token invalid, http=%d\n", http_status);
    } else {
        Serial.printf("[PVE] fetch %s, http=%d\n", PveClient::resultName(result), http_status);
    }
    return FetchAttempt::Failed;
}

uint32_t retry_delay_ms(uint32_t failures) {
    uint32_t delay = kRetryMinMs;
    for (uint32_t i = 1; i < failures && delay < kRetryMaxMs; ++i) {
        delay *= 2;
    }
    if (delay > kRetryMaxMs) delay = kRetryMaxMs;
    return delay;
}

void pve_task(void*) {
    Serial.println("[PVE] task started");

    bool prev_visible = false;
    bool force_fetch = true;
    uint32_t next_attempt_ms = 0;

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(kCheckPeriodMs));

        bool visible = (app_event_group_wait_bits(kPvePageVisibleBit, pdFALSE, pdTRUE, 0) &
                        kPvePageVisibleBit) != 0;
        if (!visible) {
            prev_visible = false;
            continue;
        }

        if (!prev_visible) {
            Serial.println("[PVE] Page became visible -> force fetch");
            prev_visible = true;
            force_fetch = true;
        }

        if (!PveClient::configured(*s_cfg)) {
            continue;
        }

        uint32_t now = millis();
        if (!force_fetch && static_cast<int32_t>(now - next_attempt_ms) < 0) {
            continue;
        }

        force_fetch = false;
        FetchAttempt attempt = do_fetch();
        if (attempt == FetchAttempt::Ok) {
            next_attempt_ms = millis() + kVisibleIntervalMs;
        } else if (attempt == FetchAttempt::Failed) {
            s_ctx->lock();
            uint32_t failures = s_ctx->pve.consecutiveFailures;
            s_ctx->unlock();
            uint32_t delay = retry_delay_ms(failures > 0 ? failures : 1);
            next_attempt_ms = millis() + delay;
            Serial.printf("[PVE] retry in %u ms\n", static_cast<unsigned>(delay));
        } else if (attempt == FetchAttempt::Skipped) {
            next_attempt_ms = millis() + 1000;
        } else {
            next_attempt_ms = millis() + kCheckPeriodMs;
        }
    }
}

}

namespace PveTask {

bool start(SystemDeps& deps) {
    s_ctx = deps.ctx;
    s_cfg = deps.cfg;
    s_wifi = deps.wifi;

    if (!PveClient::configured(*deps.cfg)) {
        Serial.println("[PVE] not configured, task not started");
        return true;
    }

    if (!ensure_fetch_lock()) {
        Serial.println("[PVE] fetch lock create failed");
        return false;
    }

    BaseType_t ret = xTaskCreatePinnedToCore(
        pve_task, "pve_task", 12288, nullptr, 2, nullptr, 1);
    if (ret != pdPASS) {
        Serial.println("[PVE] task create FAILED");
        return false;
    }
    Serial.println("[PVE] task created OK");
    return true;
}

bool refresh_all() {
    FetchAttempt attempt = do_fetch();
    return attempt == FetchAttempt::Ok ||
           attempt == FetchAttempt::Skipped ||
           attempt == FetchAttempt::NotConfigured;
}

}
