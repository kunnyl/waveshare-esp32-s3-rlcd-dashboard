#include <Arduino.h>
#include <WiFi.h>

#include "hal/display.h"
#include "hal/wifi_mgr.h"
#include "hal/ntp_clock.h"
#include "hal/buttons.h"
#include "hal/power.h"
#include "hal/sensor.h"
#include "hal/pcf85063.h"
#include "hal/boot_screen.h"
#include "hal/geo_lookup.h"

#include "core/data_context.h"
#include "core/ipage.h"
#include "core/data_provider.h"
#include "core/page_manager.h"
#include "core/app_event_group.h"
#include "core/system_tasks.h"
#include "core/mem_baseline.h"

#include "pages/page_clock.h"
#include "pages/page_weather.h"
#include "pages/page_calendar.h"
#include "pages/page_almanac.h"
#include "pages/page_synology.h"

#include "utils/config_store.h"
#include "utils/lunar.h"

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

static Display display;
static WifiMgr wifiMgr;
static NtpClock ntpClock;
static Power power;
static Sensor sensor;
static Pcf85063 rtc;

static ConfigStore configStore;
static DeviceConfig deviceConfig;

static DataContext dataCtx;
static PageManager pageMgr;

static LocalProvider localProvider;
static ApiProvider apiProvider{deviceConfig};

static PageClock pageClock{display};
static PageWeather pageWeather;
static PageCalendar pageCalendar;
static PageAlmanac pageAlmanac;
static PageSynology pageSynology;

static bool tryLoadConfig() {
    if (configStore.load(deviceConfig)) {
        Serial.println("[Config] Loaded saved config");
        return true;
    }
    Serial.println("[Config] No saved config");
    return false;
}

static void runConfigPortal() {
    String ssid = wifiMgr.getPortalSSID();
    const char* ip = "192.168.4.1";
    char detail[128];

    Serial.println("[Portal] SSID: " + ssid);
    Serial.println("[Portal] IP: " + String(ip));

    snprintf(detail, sizeof(detail), "1. 连接 WiFi: %s\n2. 浏览器打开: %s",
             ssid.c_str(), ip);
    BootScreen::show("配网模式", detail);
    bool ok = wifiMgr.startConfigPortal();
    if (ok) {
        BootScreen::updateStatus("配置已保存，正在重启...");
        Serial.println("[Config] Saving new config...");
        configStore.save(deviceConfig);
        Serial.println("[Config] Saved! Rebooting...");
        delay(500);
        ESP.restart();
        return;
    }

    if (pageMgr.pageCount() > 0) {
        BootScreen::finish();
        display.loop();
    } else {
        BootScreen::updateStatus("配网已退出");
        BootScreen::updateDetail("长按 S1+BOOT 可重新进入配网");
        display.loop();
    }
    Serial.println("[Portal] Closed without saving");
}

static void fillDataContextSync() {
    ntpClock.getTime(dataCtx.local);
    dataCtx.epoch = ntpClock.getEpoch();

    dataCtx.wifiRSSI = wifiMgr.isConnected() ? wifiMgr.getRSSI() : 0;

    sensor.readTempHumid(dataCtx.indoorTemp, dataCtx.indoorHumid);
    dataCtx.batteryVoltage = sensor.readBatteryVoltage();
    dataCtx.batteryLevel = sensor.readBatteryLevel();

    static bool usbLatched = false;
    if (dataCtx.batteryVoltage > 4.02f) usbLatched = true;
    if (dataCtx.batteryVoltage < 3.85f) usbLatched = false;
    power.setUSBStatus(usbLatched);
    dataCtx.isUSBPowered = usbLatched;

    LunarDate lunar;
    if (Lunar::solarToLunar(
        dataCtx.local.tm_year + 1900,
        dataCtx.local.tm_mon + 1,
        dataCtx.local.tm_mday,
        lunar)) {
        Lunar::formatLunarStr(lunar, dataCtx.lunarDate, sizeof(dataCtx.lunarDate));
        Lunar::formatGanZhiStr(lunar, dataCtx.lunarGanZhi, sizeof(dataCtx.lunarGanZhi));
    } else {
        snprintf(dataCtx.lunarDate, sizeof(dataCtx.lunarDate), "--");
    }
}

static void onWiFiEvent(WiFiEvent_t event) {
    switch (event) {
        case ARDUINO_EVENT_WIFI_STA_GOT_IP:
            app_event_group_set_bits(kWifiConnectedBit);
            Serial.printf("[WiFi] STA GOT_IP event -> kick weather task, IP=%s\n", WiFi.localIP().toString().c_str());
            break;
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
            app_event_group_set_bits(kWifiLostBit);
            Serial.println("[WiFi] STA disconnected");
            break;
        default:
            break;
    }
}

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println("\n===== RLCD Dashboard Boot (RTOS) =====");

    app_event_group_init();
    configStore.begin();

    if (!display.begin()) {
        Serial.println("[Init] Display initialization failed, entering safe idle state");
        return;
    }
    memBaselineLog("lvgl_init_done");
    BootScreen::show();
    memBaselineLog("boot_screen_shown");
    Serial.println("[Init] Display+LVGL OK");

    BootScreen::updateDetail("初始化电源...");
    power.begin();
    Serial.println("[Init] Power OK");

    BootScreen::updateDetail("初始化按键...");
    Buttons::instance().begin();
    Serial.println("[Init] Buttons OK");

    BootScreen::updateDetail("初始化传感器...");
    sensor.begin();
    Serial.println("[Init] Sensor OK");

    BootScreen::updateDetail("初始化 RTC...");
    if (rtc.begin(sensor.getI2CBus())) {
        if (rtc.restoreToSystem()) {
            Serial.println("[Init] RTC time restored to system clock");
        } else {
            Serial.println("[Init] RTC restore failed (no backup battery?)");
        }
    } else {
        Serial.println("[Init] RTC not found, skip");
    }

    tryLoadConfig();

    if (strlen(deviceConfig.qweatherKey) == 0 && strlen(QWEATHER_KEY) > 0) {
        strncpy(deviceConfig.qweatherKey, QWEATHER_KEY, sizeof(deviceConfig.qweatherKey) - 1);
        deviceConfig.qweatherKey[sizeof(deviceConfig.qweatherKey) - 1] = '\0';
        Serial.println("[Config] qweatherKey filled from .env");
    }
    if (strlen(deviceConfig.qweatherHost) == 0 && strlen(QWEATHER_HOST) > 0) {
        strncpy(deviceConfig.qweatherHost, QWEATHER_HOST, sizeof(deviceConfig.qweatherHost) - 1);
        deviceConfig.qweatherHost[sizeof(deviceConfig.qweatherHost) - 1] = '\0';
        Serial.println("[Config] qweatherHost filled from .env");
    }
    wifiMgr.begin(deviceConfig);
    WiFi.onEvent(onWiFiEvent);

    BootScreen::updateStatus("正在连接 WiFi...");
    BootScreen::updateDetail(deviceConfig.wifiSSID[0] ? deviceConfig.wifiSSID : "无已保存配置");
    bool connected = wifiMgr.connect(15000);
    if (!connected) {
        Serial.println("[Init] WiFi not connected, starting portal...");
        runConfigPortal();
        return;
    }

    BootScreen::updateStatus("解析位置...");
    BootScreen::updateDetail("地理编码查询");
    if (GeoLookup::query(deviceConfig)) {
        configStore.save(deviceConfig);
        Serial.println("[Init] Location resolved and saved");
    }

    BootScreen::updateStatus("同步时间...");
    BootScreen::updateDetail("NTP 服务器");
    ntpClock.begin();
    if (ntpClock.sync()) {
        rtc.syncFromSystem();
    }

    fillDataContextSync();
    memBaselineLog("data_sync_done");

    BootScreen::updateStatus("创建系统任务...");
    BootScreen::updateDetail("RTOS Task");
    SystemDeps deps{&dataCtx, &deviceConfig, &wifiMgr, &ntpClock, &sensor, &power, &apiProvider, &rtc};
    auto result = SystemTasks::createAll(deps);
    Serial.printf("[Init] Tasks: data=%d weather=%d\n", result.data_ok, result.weather_ok);

    BootScreen::updateStatus("加载界面...");
    BootScreen::updateDetail("即将完成");
    memBaselineLog("pages_register_before");
    pageMgr.registerPage(&pageClock);
    pageMgr.registerPage(&pageWeather);
    pageMgr.registerPage(&pageCalendar);
    pageMgr.registerPage(&pageAlmanac);
    pageMgr.registerPage(&pageSynology);
    memBaselineLog("pages_register_after");
    pageMgr.begin();
    BootScreen::finish();
    memBaselineLog("boot_screen_finished");

    dataCtx.lock();
    pageMgr.update(dataCtx);
    dataCtx.unlock();
    memBaselineLog("boot_first_update_done");

    Serial.println("[Init] Boot complete\n");
}

void loop() {
    if (!display.isReady()) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        return;
    }

    Buttons& buttons = Buttons::instance();
    Buttons::Event ev;
    while ((ev = buttons.popEvent()) != Buttons::Event::None) {
        switch (ev) {
            case Buttons::Event::S1Click:
                Serial.println("[Loop] S1 clicked -> next page");
                pageMgr.nextPage(dataCtx);
                break;
            case Buttons::Event::S1DoubleClick:
                Serial.println("[Loop] S1 double clicked");
                break;
            case Buttons::Event::S1LongPress:
                Serial.println("[Loop] S1 long press");
                break;
            case Buttons::Event::S1BootLongPress:
                Serial.println("[Loop] S1+BOOT long press -> config portal");
                runConfigPortal();
                break;
            default:
                break;
        }
    }

    dataCtx.lock();
    pageMgr.update(dataCtx);
    dataCtx.unlock();

    display.loop();
    memBaselinePoll(60000);

    vTaskDelay(pdMS_TO_TICKS(50));
}
