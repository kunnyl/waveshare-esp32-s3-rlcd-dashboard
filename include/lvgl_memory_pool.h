#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Reserve the aligned PSRAM block that backs LVGL's built-in TLSF pool.
// Must be called after PSRAM is initialized and before lv_init().
bool lvgl_memory_pool_reserve(size_t size);

// LV_MEM_POOL_ALLOC callback used by LVGL 9 built-in allocator.
void* lvgl_memory_pool(size_t size);

#ifdef __cplusplus
}
#endif
