#include "lvgl_memory_pool.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

namespace {

constexpr size_t kPoolAlignment = 8;
constexpr uint32_t kPoolCaps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;

uint8_t* s_pool = nullptr;
size_t s_pool_size = 0;
bool s_pool_claimed = false;

} // namespace

extern "C" bool lvgl_memory_pool_reserve(size_t size) {
    if (size == 0 || (size % kPoolAlignment) != 0) {
        Serial.printf("[LVGL-MEM] invalid pool size %lu\n", (unsigned long)size);
        return false;
    }
    if (s_pool != nullptr) {
        if (s_pool_claimed) {
            Serial.println("[LVGL-MEM] pool already claimed by lv_init");
            return false;
        }
        if (s_pool_size != size) {
            Serial.printf("[LVGL-MEM] pool size mismatch reserved=%lu requested=%lu\n",
                          (unsigned long)s_pool_size, (unsigned long)size);
            return false;
        }
        return true;
    }
    if (!psramFound()) {
        Serial.println("[LVGL-MEM] PSRAM not initialized");
        return false;
    }

    void* mem = heap_caps_aligned_alloc(kPoolAlignment, size, kPoolCaps);
    if (mem == nullptr) {
        Serial.printf("[LVGL-MEM] PSRAM pool alloc failed size=%lu psram_free=%lu psram_largest=%lu\n",
                      (unsigned long)size,
                      (unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                      (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
        return false;
    }

    s_pool = static_cast<uint8_t*>(mem);
    s_pool_size = size;
    s_pool_claimed = false;
    Serial.printf("[LVGL-MEM] pool reserved addr=%p size=%lu align=%lu\n",
                  s_pool,
                  (unsigned long)s_pool_size,
                  (unsigned long)kPoolAlignment);
    return true;
}

extern "C" void* lvgl_memory_pool(size_t size) {
    if (s_pool == nullptr || s_pool_size != size || s_pool_claimed) {
        Serial.printf("[LVGL-MEM] pool callback rejected addr=%p reserved=%lu requested=%lu claimed=%d\n",
                      s_pool,
                      (unsigned long)s_pool_size,
                      (unsigned long)size,
                      s_pool_claimed ? 1 : 0);
        return nullptr;
    }
    s_pool_claimed = true;
    return s_pool;
}
