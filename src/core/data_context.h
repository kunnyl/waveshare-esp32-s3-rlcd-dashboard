#pragma once

#include <Arduino.h>
#include <time.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

struct DataContext {
    SemaphoreHandle_t mutex;

    time_t      epoch;
    struct tm   local;

    float       indoorTemp;
    float       indoorHumid;
    float       batteryVoltage;
    uint8_t     batteryLevel;
    bool        isUSBPowered;
    int         wifiRSSI;

    char        lunarDate[16];
    char        lunarGanZhi[24];

    bool        weatherValid;
    uint32_t    weatherVersion;
    char        weatherCity[24];
    char        weatherIcon[8];
    char        weatherDesc[16];
    float       weatherTemp;
    float       weatherFeels;
    float       weatherTempMin;
    float       weatherTempMax;
    float       weatherHumidity;
    float       weatherWind;
    char        sunrise[16];
    char        sunset[16];

    static constexpr int kForecastDays = 6;
    static constexpr int kMaxAlerts = 3;
    static constexpr int kAlertTitleLen = 96;

    struct ForecastDay {
        bool    valid;
        char    date[12];
        char    icon[8];
        char    desc[24];
        float   tempMax;
        float   tempMin;
        char    sunrise[16];
        char    sunset[16];
        char    windDir[16];
        char    windScale[8];
        int     humidity;
    };
    ForecastDay forecast[kForecastDays];

    struct AirInfo {
        bool    valid;
        char    aqi[8];
        char    category[16];
    };
    AirInfo air;

    struct AlertInfo {
        bool    active;
        int     count;
        char    titles[kMaxAlerts][kAlertTitleLen];
    };
    AlertInfo alert;

    bool        almanacValid;
    uint32_t    almanacVersion;
    char        almanacDate[16];
    char        almanacYi[80];
    char        almanacJi[80];
    char        almanacChong[32];
    char        almanacSha[24];
    char        almanacShenwei[80];
    char        almanacXingsu[32];
    char        almanacJianshen[16];
    char        almanacPengzu[32];
    char        almanacGanzhiDay[8];
    char        almanacGanzhiYear[8];
    char        almanacGanzhiMonth[8];
    char        almanacShengxiao[8];
    char        almanacLunarMonth[16];
    char        almanacLunarMonthAlt[16];
    char        almanacLunarDay[16];
    char        almanacWuxingNaDay[16];
    char        almanacTaishen[120];
    char        almanacFestival[32];
    char        almanacLunarFestival[32];
    char        almanacJieqi[32];
    char        almanacConstellation[16];

    struct {
        bool    running;
        bool    isFocusPhase;
        uint8_t remainingSec;
        uint8_t completedToday;
    } pomodoro;

    static constexpr int kMaxPveSlots = 4;
    static constexpr int kPveNodeLen = 32;
    static constexpr int kPveGuestNameLen = 40;
    static constexpr int kPveStoppedNamesLen = 128;

    struct PveGuest {
        int     vmid;
        char    name[kPveGuestNameLen];
        char    type[8];
        uint8_t cpuPct;
        uint8_t memPct;
    };

    struct PveData {
        char    node[kPveNodeLen];
        uint8_t cpuPct;
        uint8_t memPct;
        uint8_t rootfsPct;
        bool    rootfsValid;
        uint32_t uptimeSec;
        int     cores;
        float   load1;
        PveGuest guests[kMaxPveSlots];
        int     guestCount;
        int     runningTotal;
        int     stoppedCount;
        char    stoppedNames[kPveStoppedNamesLen];
    };

    struct Pve {
        bool    valid;
        bool    dirty;
        bool    lastOk;
        bool    tokenInvalid;
        uint32_t lastSuccessMs;
        uint32_t consecutiveFailures;
        PveData data;
    };

    Pve pve;

    static constexpr int kMaxNasDisks = 4;
    static constexpr int kMaxNasVols  = 4;
    static constexpr int kMaxNasDockers = 48;

    struct NasDisk {
        char    name[16];
        char    vendor[12];
        char    model_short[16];
        float   sizeGB;
        int     temp;
        char    status[12];
        char    smart[12];
    };

    struct NasVol {
        char    id[16];
        char    path[12];
        float   usedPct;
        float   usedGB;
        float   totalGB;
        char    status[12];
    };

    struct Nas {
        bool    valid;
        bool    dockerValid;
        bool    dirty;
        uint32_t lastFetchMs;
        uint32_t consecutiveFailures;

        char    model[32];
        char    firmware[64];
        uint32_t upTimeSec;

        int     sysTemp;
        float   cpuUsage;
        float   memUsage;
        float   netRxBps;
        float   netTxBps;

        int     diskCount;
        NasDisk disks[kMaxNasDisks];

        int     volCount;
        NasVol  volumes[kMaxNasVols];

        int     dockerRunning;
        int     dockerStopped;
        int     dockerError;
        int     dockerCreated;
        int     dockerTotal;
    };

    Nas nas;

    DataContext() {
        memset(this, 0, sizeof(*this));
        mutex = xSemaphoreCreateMutex();
    }

    void lock()   { if (mutex) xSemaphoreTake(mutex, portMAX_DELAY); }
    void unlock() { if (mutex) xSemaphoreGive(mutex); }
};