#include "canvas_buffer.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <string.h>

namespace {

constexpr size_t kCanvasAlignment = 16;
constexpr uint32_t kPsramCaps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
constexpr uint32_t kInternalCaps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
constexpr uint32_t kSmallFallbackMaxBytes = 12 * 1024;

void* alloc_aligned_zeroed(size_t size, uint32_t caps) {
    void* mem = heap_caps_aligned_alloc(kCanvasAlignment, size, caps);
    if (mem) {
        memset(mem, 0, size);
    }
    return mem;
}

} // namespace

bool canvasBufferAlloc(CanvasBuffer* out,
                       int32_t width,
                       int32_t height,
                       lv_color_format_t format,
                       const char* owner) {
    if (!out) return false;
    const char* tag = owner ? owner : "canvas";
    if (out->data) {
        Serial.printf("[CanvasBuf] %s alloc rejected: handle already owns %lu bytes at %p\n",
                      tag, (unsigned long)out->size, out->data);
        return false;
    }
    *out = CanvasBuffer();

    if (width <= 0 || height <= 0) {
        Serial.printf("[CanvasBuf] %s invalid size %dx%d\n", tag, (int)width, (int)height);
        return false;
    }

    uint32_t bpp = lv_color_format_get_size(format);
    if (bpp == 0) {
        Serial.printf("[CanvasBuf] %s unsupported format=%d\n", tag, (int)format);
        return false;
    }
    uint32_t stride = lv_draw_buf_width_to_stride((uint32_t)width, format);
    if (stride == 0 ||
        (uint64_t)stride * (uint64_t)(uint32_t)height > (uint64_t)UINT32_MAX) {
        Serial.printf("[CanvasBuf] %s size overflow %dx%d format=%d\n",
                      tag, (int)width, (int)height, (int)format);
        return false;
    }
    uint32_t bytes = stride * (uint32_t)height;

    uint32_t caps = kPsramCaps;
    bool psram = true;
    void* mem = alloc_aligned_zeroed(bytes, kPsramCaps);
    if (!mem && bytes <= kSmallFallbackMaxBytes) {
        Serial.printf("[CanvasBuf] %s psram alloc failed %dx%d bytes=%lu, fallback internal\n",
                      tag, (int)width, (int)height, (unsigned long)bytes);
        mem = alloc_aligned_zeroed(bytes, kInternalCaps);
        caps = kInternalCaps;
        psram = false;
    }
    if (!mem) {
        Serial.printf("[CanvasBuf] %s alloc failed %dx%d format=%d stride=%lu bytes=%lu psram_free=%lu psram_largest=%lu internal_free=%lu\n",
                      tag, (int)width, (int)height, (int)format,
                      (unsigned long)stride, (unsigned long)bytes,
                      (unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                      (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
                      (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
        return false;
    }

    out->data = static_cast<uint8_t*>(mem);
    out->size = bytes;
    out->width = width;
    out->height = height;
    out->format = format;
    out->psram = psram;
    Serial.printf("[CanvasBuf] %s alloc %dx%d format=%d stride=%lu bytes=%lu addr=%p mem=%s\n",
                  tag, (int)width, (int)height, (int)format,
                  (unsigned long)stride, (unsigned long)bytes,
                  out->data, psram ? "psram" : "internal");
    return true;
}

void canvasBufferRelease(lv_obj_t** canvas, CanvasBuffer* buf) {
    if (canvas && *canvas) {
        lv_obj_delete(*canvas);
        *canvas = nullptr;
    }
    canvasBufferFree(buf);
}

void canvasBufferFree(CanvasBuffer* buf) {
    if (!buf || !buf->data) return;
    Serial.printf("[CanvasBuf] free %dx%d bytes=%lu addr=%p mem=%s\n",
                  (int)buf->width, (int)buf->height,
                  (unsigned long)buf->size, buf->data,
                  buf->psram ? "psram" : "internal");
    heap_caps_free(buf->data);
    *buf = CanvasBuffer();
}
