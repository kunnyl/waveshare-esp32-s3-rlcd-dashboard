#pragma once

#include <stddef.h>
#include <stdint.h>

inline constexpr float kBatterySocEmptyVoltage = 3.00f;
inline constexpr float kBatterySocFullVoltage = 4.12f;
inline constexpr float kBatteryChargeVoltageOffset = 0.10f;
inline constexpr float kBatteryVoltageEmaAlpha = 0.40f;

struct BatterySocOcvPoint {
    float voltage;
    int percent;
};

inline constexpr BatterySocOcvPoint kBatteryDischargeOcvTable[] = {
    {3.00f, 0},
    {3.30f, 5},
    {3.50f, 15},
    {3.60f, 30},
    {3.70f, 50},
    {3.80f, 70},
    {3.90f, 85},
    {4.00f, 95},
    {4.12f, 100},
};

inline constexpr size_t kBatteryDischargeOcvTableCount =
    sizeof(kBatteryDischargeOcvTable) / sizeof(kBatteryDischargeOcvTable[0]);

struct BatterySocTracker {
    float ema_voltage = 0.0f;
    bool ema_valid = false;
    int displayed_percent = -1;
};

inline int battery_soc_clamp_percent(int percent) {
    if (percent < 0) return 0;
    if (percent > 100) return 100;
    return percent;
}

inline int battery_soc_from_ocv_table(float voltage) {
    if (voltage <= kBatteryDischargeOcvTable[0].voltage) return 0;
    if (voltage >= kBatteryDischargeOcvTable[kBatteryDischargeOcvTableCount - 1].voltage) return 100;
    for (size_t i = 1; i < kBatteryDischargeOcvTableCount; ++i) {
        if (voltage <= kBatteryDischargeOcvTable[i].voltage) {
            float v0 = kBatteryDischargeOcvTable[i - 1].voltage;
            float v1 = kBatteryDischargeOcvTable[i].voltage;
            int p0 = kBatteryDischargeOcvTable[i - 1].percent;
            int p1 = kBatteryDischargeOcvTable[i].percent;
            float t = (voltage - v0) / (v1 - v0);
            return battery_soc_clamp_percent((int)(p0 + t * (p1 - p0) + (t >= 0 ? 0.5f : -0.5f)));
        }
    }
    return 100;
}

inline float battery_voltage_ema(BatterySocTracker* tracker, float sample, float alpha = kBatteryVoltageEmaAlpha) {
    if (!tracker) return sample;
    if (!tracker->ema_valid) {
        tracker->ema_voltage = sample;
        tracker->ema_valid = true;
        return sample;
    }
    tracker->ema_voltage = alpha * sample + (1.0f - alpha) * tracker->ema_voltage;
    return tracker->ema_voltage;
}

inline int battery_soc_from_voltage(float voltage, bool charging) {
    float lookup = voltage;
    if (charging) {
        lookup = voltage - kBatteryChargeVoltageOffset;
        if (lookup < kBatterySocEmptyVoltage) lookup = kBatterySocEmptyVoltage;
    }
    return battery_soc_from_ocv_table(lookup);
}

inline int battery_display_soc(BatterySocTracker* tracker, float voltage, bool charging) {
    float smoothed = battery_voltage_ema(tracker, voltage);
    int instant = battery_soc_from_voltage(smoothed, charging);
    if (!tracker) return instant;
    if (tracker->displayed_percent < 0) {
        tracker->displayed_percent = instant;
        return instant;
    }
    int current = tracker->displayed_percent;
    if (instant > current + 3) instant = current + 3;
    if (instant < current - 5) instant = current - 5;
    tracker->displayed_percent = instant;
    return instant;
}