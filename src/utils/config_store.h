#pragma once

#include <Arduino.h>
#include <Preferences.h>

struct DeviceConfig {
    static constexpr uint32_t kClockRefreshMs = 1000;
    static constexpr uint32_t kWeatherRefreshMs = 1800000;
    static constexpr uint32_t kAlmanacRefreshMs = 86400000;

    static constexpr uint8_t kAllPagesMask = 0x0F;

    char wifiSSID[33] = "";
    char wifiPassword[65] = "";

    char location[32] = "";
    char locationId[16] = "";
    float latitude = 0.0f;
    float longitude = 0.0f;
    char weatherSource[16] = "qweather";

    char qweatherKey[64] = "";
    char qweatherHost[64] = "";
    char almanacKey[33] = "";

    char synoHost[64] = "";
    uint16_t synoPort = 5000;
    char synoUser[33] = "";
    char synoPasswd[65] = "";
    bool synoUseHTTPS = false;
    uint16_t synoDockerPort = 0;

    char pveHost[64] = "";
    uint16_t pvePort = 8006;
    char pveTokenId[128] = "";
    char pveTokenSecret[128] = "";
    bool pveTlsVerify = false;

    uint8_t pageEnabledMask = kAllPagesMask;

    bool usbPowered = true;
};

class ConfigStore {
public:
    ConfigStore() {}
    ~ConfigStore() {}

    void begin() {
        prefs.begin("dashboard", false);
    }

    bool load(DeviceConfig& cfg) {
        if (!prefs.getBool("initialized", false)) {
            Serial.println("[ConfigStore] key 'initialized' not found");
            return false;
        }
        prefs.getString("wifi_ssid", cfg.wifiSSID, sizeof(cfg.wifiSSID));
        prefs.getString("wifi_pswd", cfg.wifiPassword, sizeof(cfg.wifiPassword));
        prefs.getString("location", cfg.location, sizeof(cfg.location));
        prefs.getString("loc_id", cfg.locationId, sizeof(cfg.locationId));
        cfg.latitude = prefs.getFloat("lat", 0.0f);
        cfg.longitude = prefs.getFloat("lon", 0.0f);
        prefs.getString("w_src", cfg.weatherSource, sizeof(cfg.weatherSource));
        prefs.getString("q_key", cfg.qweatherKey, sizeof(cfg.qweatherKey));
        prefs.getString("q_host", cfg.qweatherHost, sizeof(cfg.qweatherHost));
        prefs.getString("alm_key", cfg.almanacKey, sizeof(cfg.almanacKey));
        prefs.getString("syno_host", cfg.synoHost, sizeof(cfg.synoHost));
        cfg.synoPort = prefs.getUShort("syno_port", 5000);
        prefs.getString("syno_user", cfg.synoUser, sizeof(cfg.synoUser));
        prefs.getString("syno_pass", cfg.synoPasswd, sizeof(cfg.synoPasswd));
        cfg.synoUseHTTPS = prefs.getBool("syno_https", false);
        cfg.synoDockerPort = prefs.getUShort("syno_dkport", 0);
        prefs.getString("pve_host", cfg.pveHost, sizeof(cfg.pveHost));
        cfg.pvePort = prefs.getUShort("pve_port", 8006);
        if (cfg.pvePort == 0) cfg.pvePort = 8006;
        prefs.getString("pve_tokid", cfg.pveTokenId, sizeof(cfg.pveTokenId));
        prefs.getString("pve_toksec", cfg.pveTokenSecret, sizeof(cfg.pveTokenSecret));
        cfg.pveTlsVerify = prefs.getBool("pve_tlsv", false);
        cfg.pageEnabledMask = prefs.getUChar("page_mask", DeviceConfig::kAllPagesMask);
        if (cfg.pageEnabledMask == 0) cfg.pageEnabledMask = DeviceConfig::kAllPagesMask;
        cfg.pageEnabledMask &= DeviceConfig::kAllPagesMask;

        prefs.remove("clk_ms");
        prefs.remove("w_ms");
        prefs.remove("alm_ms");

        Serial.printf("[ConfigStore] loaded ssid=%s location=%s lat=%.4f lon=%.4f page_mask=0x%02X\n",
            cfg.wifiSSID, cfg.location, cfg.latitude, cfg.longitude, cfg.pageEnabledMask);
        return true;
    }

    void save(const DeviceConfig& cfg) {
        prefs.putString("wifi_ssid", cfg.wifiSSID);
        prefs.putString("wifi_pswd", cfg.wifiPassword);
        prefs.putString("location", cfg.location);
        prefs.putString("loc_id", cfg.locationId);
        prefs.putFloat("lat", cfg.latitude);
        prefs.putFloat("lon", cfg.longitude);
        prefs.putString("w_src", cfg.weatherSource);
        prefs.putString("q_key", cfg.qweatherKey);
        prefs.putString("q_host", cfg.qweatherHost);
        prefs.putString("alm_key", cfg.almanacKey);
        prefs.putString("syno_host", cfg.synoHost);
        prefs.putUShort("syno_port", cfg.synoPort);
        prefs.putString("syno_user", cfg.synoUser);
        prefs.putString("syno_pass", cfg.synoPasswd);
        prefs.putBool("syno_https", cfg.synoUseHTTPS);
        prefs.putUShort("syno_dkport", cfg.synoDockerPort);
        prefs.putString("pve_host", cfg.pveHost);
        prefs.putUShort("pve_port", cfg.pvePort);
        prefs.putString("pve_tokid", cfg.pveTokenId);
        prefs.putString("pve_toksec", cfg.pveTokenSecret);
        prefs.putBool("pve_tlsv", cfg.pveTlsVerify);
        prefs.putUChar("page_mask", cfg.pageEnabledMask);
        prefs.putBool("initialized", true);
        Serial.printf("[ConfigStore] saved ssid=%s location=%s init=%d\n",
            cfg.wifiSSID, cfg.location, prefs.getBool("initialized", false));
        prefs.end();
        prefs.begin("dashboard", false);
    }

    bool isInitialized() { return prefs.getBool("initialized", false); }

private:
    Preferences prefs;
};