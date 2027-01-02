#pragma once

#include <stdint.h>
#include <lvgl.h>

// Owns one canvas pixel buffer allocated by CanvasBufferManager.
// The LVGL canvas object only references this memory; it never frees it.
// Lifecycle contract:
//   1. Delete the LVGL canvas object first (or use canvasBufferRelease()).
//   2. Then free the CanvasBuffer pixel memory.
//   3. The Screen itself is deleted last by PageManager.
// A CanvasBuffer passed to canvasBufferAlloc() must be empty; an existing
// allocation is rejected and never silently leaked or overwritten.
struct CanvasBuffer {
    uint8_t* data = nullptr;
    uint32_t size = 0;
    int32_t width = 0;
    int32_t height = 0;
    lv_color_format_t format = LV_COLOR_FORMAT_UNKNOWN;
    bool psram = false;

    bool valid() const { return data != nullptr; }
};

// Allocate a zero-initialized, aligned canvas buffer.
// Default policy: PSRAM first; small buffers (<= 12KB) may fall back to
// internal RAM when PSRAM allocation fails. Large buffers stay PSRAM-only.
bool canvasBufferAlloc(CanvasBuffer* out,
                       int32_t width,
                       int32_t height,
                       lv_color_format_t format,
                       const char* owner);

// Delete the LVGL canvas object that references this buffer (if present),
// clear the pointer, then free the pixel buffer. Safe to call repeatedly.
void canvasBufferRelease(lv_obj_t** canvas, CanvasBuffer* buf);

// Release the pixel buffer and reset the handle. Safe to call repeatedly.
// Callers must delete the LVGL canvas object before calling this directly.
void canvasBufferFree(CanvasBuffer* buf);
