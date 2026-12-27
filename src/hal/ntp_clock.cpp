#include "ntp_clock.h"
#include <WiFi.h>
#include <esp_sntp.h>

NtpClock::NtpClock() : synced(false), lastSyncEpoch(0) {}

void NtpClock::begin() {
    configTime(8 * 3600, 0, "ntp.aliyun.com", "cn.pool.ntp.org", "time.cloudflare.com");
    Serial.println("[NTP] configTime done, syncing...");
}

bool NtpClock::sync() {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[NTP] WiFi not connected, skip sync");
        return false;
    }
    Serial.println("[NTP] waiting for SNTP...");
    uint32_t start = millis();
    while (millis() - start < 15000) {
        if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED
            && time(nullptr) > 1700000000) {
            synced = true;
            lastSyncEpoch = time(nullptr);
            Serial.printf("[NTP] synced OK: %ld\n", (long)lastSyncEpoch);
            return true;
        }
        delay(100);
    }
    if (time(nullptr) > 1700000000) {
        synced = true;
        lastSyncEpoch = time(nullptr);
        Serial.printf("[NTP] SNTP not yet COMPLETED but time valid: %ld\n", (long)time(nullptr));
        return true;
    }
    Serial.println("[NTP] sync failed: time still invalid");
    return false;
}

bool NtpClock::forceSync() {
    return sync();
}

void NtpClock::getTime(struct tm& out) {
    time_t t = time(nullptr);
    if (t < 1700000000) t = lastSyncEpoch;
    localtime_r(&t, &out);
}

time_t NtpClock::getEpoch() {
    time_t t = time(nullptr);
    if (t < 1700000000) t = lastSyncEpoch;
    return t;
}