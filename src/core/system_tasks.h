#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

class DataContext;
class DeviceConfig;
class WifiMgr;
class NtpClock;
class Sensor;
class Power;
class ApiProvider;
class Pcf85063;

struct SystemDeps {
    DataContext* ctx;
    DeviceConfig* cfg;
    WifiMgr* wifi;
    NtpClock* ntp;
    Sensor* sensor;
    Power* power;
    ApiProvider* api;
    Pcf85063* rtc;
};

struct AppTaskStartupResult {
    bool data_ok = false;
    bool weather_ok = false;
};

namespace SystemTasks {
    AppTaskStartupResult createAll(SystemDeps& deps);
}