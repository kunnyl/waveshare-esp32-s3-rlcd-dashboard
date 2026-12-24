#include "wifi_mgr.h"
#include "wifi_portal.h"
#include "../core/app_event_group.h"
#include "esp_mac.h"

#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif
#ifndef QWEATHER_KEY
#define QWEATHER_KEY ""
#endif
#ifndef QWEATHER_HOST
#define QWEATHER_HOST ""
#endif

WifiMgr::WifiMgr() : config(nullptr) {}

void WifiMgr::begin(DeviceConfig& cfg) {
    config = &cfg;
}

String WifiMgr::getPortalSSID() {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char suffix[5];
    snprintf(suffix, sizeof(suffix), "%02X%02X", mac[4], mac[5]);
    return String("Dashboard-") + suffix;
}

bool WifiMgr::connect(uint32_t timeoutMs) {
    WiFi.mode(WIFI_STA);

    const char* ssid = nullptr;
    const char* password = nullptr;

    bool hasSavedConfig = (config && strlen(config->wifiSSID) > 0);

    if (hasSavedConfig) {
        ssid = config->wifiSSID;
        password = config->wifiPassword;
        Serial.printf("[WiFi] Using saved: %s\n", ssid);
    } else if (strlen(WIFI_SSID) > 0) {
        ssid = WIFI_SSID;
        password = WIFI_PASSWORD;
        Serial.printf("[WiFi] Using .env default: %s\n", ssid);
    } else {
        Serial.println("[WiFi] No WiFi config available");
        return false;
    }

    app_event_group_clear_bits(kWifiConnectedBit);
    WiFi.begin(ssid, password);

    EventBits_t bits = app_event_group_wait_bits(
        kWifiConnectedBit, pdTRUE, pdFALSE, pdMS_TO_TICKS(timeoutMs));

    if (bits & kWifiConnectedBit) {
        Serial.printf("[WiFi] Connected (GOT_IP)! IP: %s RSSI: %d dBm\n",
            WiFi.localIP().toString().c_str(), WiFi.RSSI());
        return true;
    }
    Serial.println("[WiFi] Connection failed (timeout)");
    return false;
}

bool WifiMgr::isConnected() {
    return WiFi.status() == WL_CONNECTED;
}

int WifiMgr::getRSSI() {
    return WiFi.RSSI();
}

void WifiMgr::disconnect() {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    Serial.println("[WiFi] Disconnected");
}

bool WifiMgr::startConfigPortal() {
    if (!config) return false;

    if (strlen(config->qweatherKey) == 0 && strlen(QWEATHER_KEY) > 0) {
        strncpy(config->qweatherKey, QWEATHER_KEY, sizeof(config->qweatherKey) - 1);
        config->qweatherKey[sizeof(config->qweatherKey) - 1] = '\0';
    }
    if (strlen(config->qweatherHost) == 0 && strlen(QWEATHER_HOST) > 0) {
        strncpy(config->qweatherHost, QWEATHER_HOST, sizeof(config->qweatherHost) - 1);
        config->qweatherHost[sizeof(config->qweatherHost) - 1] = '\0';
    }

    String portalSSID = getPortalSSID();
    Serial.printf("[Portal] Starting AP: %s\n", portalSSID.c_str());

    if (!WifiPortal::start(*config, portalSSID)) {
        Serial.println("[Portal] Failed to start HTTP server");
        return false;
    }

    const uint32_t portalTimeoutMs = 10 * 60 * 1000UL;
    uint32_t startMs = millis();

    while (WifiPortal::isActive()) {
        uint32_t elapsed = millis() - startMs;

        if (WifiPortal::status() == 2) {
            Serial.println("[Portal] Config saved, stop and reconnect");
            WifiPortal::stop();
            delay(300);
            return true;
        }

        if (elapsed > portalTimeoutMs) {
            Serial.println("[Portal] Timeout, stopping");
            WifiPortal::stop();
            return false;
        }

        delay(200);
    }

    return true;
}