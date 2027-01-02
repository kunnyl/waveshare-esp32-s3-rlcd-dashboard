#include "display.h"
#include "lvgl_memory_pool.h"
#include <freertos/FreeRTOS.h>
#include <esp_timer.h>
#include <esp_log.h>
#include <esp_heap_caps.h>

static const char* TAG = "Display";

static DisplayPort* s_rlcd = NULL;

static constexpr int kDrawBufferRows = 40;
static constexpr size_t kDrawBufferAlign = 16;
static constexpr int kMaxFlushRanges = 8;
static constexpr int kFlushRangeMergeGap = 4;
static constexpr int kDisplayPartialMaxWidth = 200;

struct FlushRange {
    int x1;
    int x2;
};

static FlushRange s_ranges[kMaxFlushRanges];
static int s_range_count = 0;
static bool s_force_full = false;

static bool ranges_touch(const FlushRange& r, int x1, int x2) {
    return x1 <= r.x2 + kFlushRangeMergeGap && x2 >= r.x1 - kFlushRangeMergeGap;
}

static void add_merged_range(int x1, int x2) {
    x1 &= ~1;
    x2 |= 1;
    if (x2 >= Display::WIDTH) x2 = Display::WIDTH - 1;
    if (x1 >= Display::WIDTH) return;

    FlushRange merged = {x1, x2};
    for (int i = 0; i < s_range_count; ) {
        if (!ranges_touch(s_ranges[i], merged.x1, merged.x2)) {
            ++i;
            continue;
        }
        if (s_ranges[i].x1 < merged.x1) merged.x1 = s_ranges[i].x1;
        if (s_ranges[i].x2 > merged.x2) merged.x2 = s_ranges[i].x2;
        --s_range_count;
        s_ranges[i] = s_ranges[s_range_count];
        i = 0;
    }
    if (s_range_count >= kMaxFlushRanges) {
        s_force_full = true;
        return;
    }
    s_ranges[s_range_count++] = merged;
}

static void lvgl_tick_cb(void*) {
    lv_tick_inc(5);
}

static uint8_t* alloc_psram_draw_buffer(size_t bytes, const char* name) {
    void* mem = heap_caps_aligned_alloc(kDrawBufferAlign, bytes,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!mem) {
        Serial.printf("[Display] %s alloc failed bytes=%lu align=%lu psram_free=%lu psram_largest=%lu\n",
                      name, (unsigned long)bytes, (unsigned long)kDrawBufferAlign,
                      (unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                      (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
        return nullptr;
    }
    if (lv_draw_buf_align(mem, LV_COLOR_FORMAT_RGB565) != mem) {
        Serial.printf("[Display] %s misaligned addr=%p\n", name, mem);
        heap_caps_free(mem);
        return nullptr;
    }
    return static_cast<uint8_t*>(mem);
}

Display::Display() : rlcd(nullptr), disp(nullptr), ready_(false) {}

bool Display::begin() {
    if (ready_) return true;
    ready_ = false;

    rlcd = new DisplayPort(12, 11, 5, 40, 41, WIDTH, HEIGHT);
    if (!rlcd) {
        Serial.println("[Display] DisplayPort alloc failed");
        return false;
    }
    rlcd->RLCD_Init();
    s_rlcd = rlcd;

    if (!lvgl_memory_pool_reserve(LV_MEM_SIZE)) {
        Serial.println("[Display] LVGL PSRAM pool reserve failed, skip lv_init");
        return false;
    }
    lv_init();

    disp = lv_display_create(WIDTH, HEIGHT);
    if (!disp) {
        Serial.println("[Display] lv_display_create failed");
        return false;
    }
    lv_display_set_flush_cb(disp, &Display::lvglFlushCallback);

    const uint32_t stride = lv_draw_buf_width_to_stride(WIDTH, LV_COLOR_FORMAT_RGB565);
    const size_t partial_buf_size = (size_t)stride * kDrawBufferRows;
    uint8_t* buf1 = alloc_psram_draw_buffer(partial_buf_size, "draw_40_1");
    uint8_t* buf2 = buf1 ? alloc_psram_draw_buffer(partial_buf_size, "draw_40_2") : nullptr;

    if (buf1 && buf2) {
        lv_display_set_buffers(disp, buf1, buf2, partial_buf_size,
                               LV_DISPLAY_RENDER_MODE_PARTIAL);
        Serial.printf("[Display] draw buffers: partial %dx%d rows x2, %lu bytes each\n",
                      WIDTH, kDrawBufferRows, (unsigned long)partial_buf_size);
    } else {
        if (buf1) heap_caps_free(buf1);
        if (buf2) heap_caps_free(buf2);
        buf1 = nullptr;
        buf2 = nullptr;

        const size_t full_buf_size = (size_t)stride * HEIGHT;
        buf1 = alloc_psram_draw_buffer(full_buf_size, "draw_full_1");
        buf2 = buf1 ? alloc_psram_draw_buffer(full_buf_size, "draw_full_2") : nullptr;
        if (!buf1 || !buf2) {
            Serial.println("[Display] full-screen draw buffer fallback failed");
            if (buf1) heap_caps_free(buf1);
            if (buf2) heap_caps_free(buf2);
            lv_display_delete(disp);
            disp = nullptr;
            return false;
        }
        lv_display_set_buffers(disp, buf1, buf2, full_buf_size,
                               LV_DISPLAY_RENDER_MODE_FULL);
        Serial.printf("[Display] draw buffers: fallback full %dx%d x2, %lu bytes each\n",
                      WIDTH, HEIGHT, (unsigned long)full_buf_size);
    }

    esp_timer_create_args_t tick_args = {};
    tick_args.callback = lvgl_tick_cb;
    tick_args.name = "lvgl_tick";
    esp_timer_handle_t tick_timer = NULL;
    esp_timer_create(&tick_args, &tick_timer);
    esp_timer_start_periodic(tick_timer, 5000);
    ready_ = true;
    return true;
}

void Display::loop() {
    if (!ready_ || !disp) return;
    lv_timer_handler();
}

void Display::lvglFlushCallback(lv_display_t* d, const lv_area_t* area, uint8_t* color_p) {
    if (!s_rlcd) { lv_display_flush_ready(d); return; }

    uint16_t* buf = (uint16_t*)color_p;
    int32_t w = lv_area_get_width(area);
    int32_t h = lv_area_get_height(area);

    for (int32_t y = 0; y < h; y++) {
        for (int32_t x = 0; x < w; x++) {
            uint16_t rgb565 = buf[y * w + x];
            uint8_t color = (rgb565 > 0x8000) ? 1 : 0;
            s_rlcd->RLCD_SetPixel(area->x1 + x, area->y1 + y, color);
        }
    }

    int rx1 = area->x1 < 0 ? 0 : area->x1;
    int rx2 = area->x2 >= WIDTH ? WIDTH - 1 : area->x2;
    if (rx1 <= rx2 && (rx2 - rx1 + 1) >= kDisplayPartialMaxWidth) {
        s_force_full = true;
    }
    add_merged_range(rx1, rx2);

    if (lv_disp_flush_is_last(d)) {
        int covered_w = 0;
        for (int i = 0; i < s_range_count; i++)
            covered_w += s_ranges[i].x2 - s_ranges[i].x1 + 1;

        if (s_force_full || covered_w >= kDisplayPartialMaxWidth || s_range_count == 0) {
            s_rlcd->RLCD_Display();
        } else {
            for (int i = 0; i < s_range_count; i++) {
                s_rlcd->RLCD_DisplayXRange(
                    (uint16_t)s_ranges[i].x1,
                    (uint16_t)s_ranges[i].x2);
            }
        }

        s_range_count = 0;
        s_force_full = false;
    }

    lv_display_flush_ready(d);
}