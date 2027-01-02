#pragma once

#include <stdint.h>

// Log one memory snapshot with the unified [MEM-BASELINE] prefix.
// Must be called from the task that owns LVGL (currently the Arduino loop task),
// after lv_init() has completed.
void memBaselineLog(const char* stage);

// Call from the main loop. Logs a periodic snapshot at most once per interval.
void memBaselinePoll(uint32_t interval_ms = 60000);
