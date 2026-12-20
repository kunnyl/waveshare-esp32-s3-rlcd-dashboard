#include "dseg_render.h"
#include <include/lvgl/widgets/lv_canvas.h>
#include <string.h>

namespace {
constexpr uint32_t kBitsPerByte = 8;
constexpr uint8_t kPackedBitMask = 0x80;

bool packed_bit_is_set(const uint8_t *bits, uint32_t bit_index) {
    if (!bits) return false;
    return (bits[bit_index / kBitsPerByte] &
            static_cast<uint8_t>(kPackedBitMask >> (bit_index % kBitsPerByte))) != 0;
}

const DsegGlyph *find_dseg_glyph(const DsegFont &font, char ch) {
    if (!font.chars || !font.glyphs) return nullptr;
    const char *pos = strchr(font.chars, ch);
    if (!pos) return nullptr;
    return &font.glyphs[pos - font.chars];
}
} // namespace

int draw_dseg_text(lv_obj_t *canvas,
                   const DsegFont &font,
                   const char *text,
                   int cursor_x,
                   int baseline_y) {
    int x_cursor = cursor_x;
    if (!canvas || !text || !font.bitmap) return x_cursor;
    for (const char *p = text; *p; ++p) {
        const DsegGlyph *glyph = find_dseg_glyph(font, *p);
        if (!glyph) continue;
        uint32_t bit = 0;
        const uint8_t *glyph_bitmap = font.bitmap + glyph->bitmap_offset;
        for (int y = 0; y < glyph->height; ++y) {
            for (int x = 0; x < glyph->width; ++x, ++bit) {
                if (packed_bit_is_set(glyph_bitmap, bit)) {
                    lv_canvas_set_px(canvas,
                                     x_cursor + glyph->x_offset + x,
                                     baseline_y + glyph->y_offset + y,
                                     lv_color_black(),
                                     LV_OPA_COVER);
                }
            }
        }
        x_cursor += glyph->x_advance;
    }
    return x_cursor;
}

void draw_bitmap(lv_obj_t* canvas,
                 const uint8_t* bits,
                 int width,
                 int height,
                 int bytes_per_row,
                 int dest_x,
                 int dest_y,
                 lv_color_t color) {
    if (!canvas || !bits) return;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            uint8_t byte = bits[y * bytes_per_row + x / 8];
            if (byte & (0x80 >> (x % 8))) {
                lv_canvas_set_px(canvas, dest_x + x, dest_y + y, color, LV_OPA_COVER);
            }
        }
    }
}