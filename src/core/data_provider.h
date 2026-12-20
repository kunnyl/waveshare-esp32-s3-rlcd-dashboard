#pragma once

#include "data_context.h"
#include "../utils/config_store.h"

class IDataProvider {
public:
    virtual ~IDataProvider() = default;
    virtual bool fetch(DataContext& ctx) = 0;
};

class LocalProvider : public IDataProvider {
public:
    LocalProvider() = default;
    bool fetch(DataContext& ctx) override;

    void setTimeSource(time_t epoch, struct tm local);
    void setSensor(float temp, float humid, float battVolt, uint8_t battLevel);
    void setWiFi(int rssi, bool usbPower);

private:
};

class ApiProvider : public IDataProvider {
public:
    ApiProvider(DeviceConfig& cfg) : config(&cfg) {}
    bool fetch(DataContext& ctx) override;

private:
    DeviceConfig* config;
};
#include <ArduinoJson.h>

bool http_get_json(const char* url, ArduinoJson::DynamicJsonDocument& doc);
