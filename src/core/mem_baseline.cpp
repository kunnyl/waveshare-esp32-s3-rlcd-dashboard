#include "mem_baseline.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <lvgl.h>
#include <string.h>

namespace {

struct HeapSnapshot {
    size_t total;
    size_t free_size;
    size_t largest;
};

// Internal RAM and PSRAM are separate capability domains on ESP32-S3:
// - MALLOC_CAP_INTERNAL selects internal SRAM heap regions only (not PSRAM).
// - MALLOC_CAP_SPIRAM selects PSRAM heap regions only (not internal SRAM).
// DMA capability is a separate constraint (MALLOC_CAP_DMA) and is intentionally
// not folded into either number.
HeapSnapshot readHeap(uint32_t caps) {
    HeapSnapshot snap;
    snap.total = heap_caps_get_total_size(caps);
    snap.free_size = heap_caps_get_free_size(caps);
    snap.largest = heap_caps_get_largest_free_block(caps);
    return snap;
}

} // namespace

void memBaselineLog(const char* stage) {
    lv_mem_monitor_t mon;
    memset(&mon, 0, sizeof(mon));
    lv_mem_monitor(&mon);

    // lv_mem_test() in LVGL 9.6.1 only validates TLSF/pool structures and
    // does not allocate. LV_USE_OS is LV_OS_NONE here, so this is called from
    // the LVGL-owning task to avoid concurrent access to the pool metadata.
    lv_result_t pool_test = lv_mem_test();
    const char* pool_test_str = (pool_test == LV_RESULT_OK) ? "OK" : "FAIL";

    HeapSnapshot internal = readHeap(MALLOC_CAP_INTERNAL);
    HeapSnapshot psram = readHeap(MALLOC_CAP_SPIRAM);

    const size_t lvgl_used = (mon.total_size >= mon.free_size)
                                 ? (mon.total_size - mon.free_size)
                                 : 0;

    Serial.printf(
        "[MEM-BASELINE] stage=%s t=%lums "
        "lvgl_total=%lu lvgl_used=%lu lvgl_free=%lu "
        "lvgl_used_cnt=%lu lvgl_free_cnt=%lu "
        "lvgl_used_pct=%u lvgl_frag_pct=%u "
        "lvgl_free_biggest=%lu lvgl_max_used=%lu lvgl_test=%s "
        "int_total=%lu int_free=%lu int_largest=%lu "
        "psram_total=%lu psram_free=%lu psram_largest=%lu\n",
        stage,
        (unsigned long)millis(),
        (unsigned long)mon.total_size,
        (unsigned long)lvgl_used,
        (unsigned long)mon.free_size,
        (unsigned long)mon.used_cnt,
        (unsigned long)mon.free_cnt,
        (unsigned)mon.used_pct,
        (unsigned)mon.frag_pct,
        (unsigned long)mon.free_biggest_size,
        (unsigned long)mon.max_used,
        pool_test_str,
        (unsigned long)internal.total,
        (unsigned long)internal.free_size,
        (unsigned long)internal.largest,
        (unsigned long)psram.total,
        (unsigned long)psram.free_size,
        (unsigned long)psram.largest);
}

void memBaselinePoll(uint32_t interval_ms) {
    static bool started = false;
    static uint32_t last_log_ms = 0;

    uint32_t now = millis();
    if (!started) {
        started = true;
        last_log_ms = now;
        return;
    }
    if (now - last_log_ms >= interval_ms) {
        last_log_ms = now;
        memBaselineLog("periodic");
    }
}
