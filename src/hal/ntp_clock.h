#pragma once

#include <Arduino.h>
#include <time.h>

class NtpClock {
public:
    NtpClock();
    void begin();
    bool sync();
    bool forceSync();
    bool isValid() const { return time(nullptr) >= 1700000000; }
    bool isSynced() const { return synced; }
    void getTime(struct tm& out);
    time_t getEpoch();
    time_t getLastSyncEpoch() const { return lastSyncEpoch; }

private:
    bool synced;
    time_t lastSyncEpoch;
};