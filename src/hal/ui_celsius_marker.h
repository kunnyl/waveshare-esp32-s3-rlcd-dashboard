#pragma once
#include <include/lvgl/lvgl.h>
#include <include/lvgl/draw/lv_draw_rect.h>
#include <include/lvgl/core/lv_obj_event.h>
#include <include/lvgl/widgets/lv_label.h>
#include <include/lvgl/font/lv_font.h>

inline void ui_celsius_marker_draw(lv_event_t *event)
{
    lv_obj_t *label = lv_event_get_target_obj(event);
    const char *text = lv_label_get_text(label);
    const lv_font_t *font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    if (!text || !font) {
        return;
    }
    lv_font_glyph_dsc_t glyph = {};
    if (!lv_font_get_glyph_dsc(font, &glyph, 'C', 0)) {
        return;
    }
    lv_area_t content;
    lv_obj_get_content_coords(label, &content);

    const char *p = text;
    char previous = 0;
    uint32_t index = 0;
    while (*p) {
        char c = *p;
        if (c == 'C' && previous == ' ' && index > 0) {
            lv_point_t space_pos, letter_pos;
            lv_label_get_letter_pos(label, index - 1, &space_pos);
            lv_label_get_letter_pos(label, index, &letter_pos);
            const int gap = letter_pos.x - space_pos.x;
            int diameter = font->line_height / 6;
            if (diameter < 3) diameter = 3;
            if (diameter > gap - 1) diameter = gap - 1;
            if (diameter >= 2 && space_pos.y == letter_pos.y) {
                const lv_coord_t x = content.x1 + space_pos.x + (gap - diameter) / 2;
                const lv_coord_t y = content.y1 + letter_pos.y + font->line_height -
                                     font->base_line - glyph.box_h - glyph.ofs_y;
                lv_area_t ring;
                ring.x1 = x;
                ring.y1 = y;
                ring.x2 = x + diameter - 1;
                ring.y2 = y + diameter - 1;

                lv_draw_rect_dsc_t style;
                lv_draw_rect_dsc_init(&style);
                style.bg_opa = LV_OPA_TRANSP;
                style.border_color = lv_obj_get_style_text_color(label, LV_PART_MAIN);
                style.border_opa = lv_obj_get_style_text_opa(label, LV_PART_MAIN);
                style.border_width = 1;
                style.radius = LV_RADIUS_CIRCLE;

                lv_layer_t *layer = lv_event_get_layer(event);
                if (layer) {
                    lv_draw_rect(layer, &style, &ring);
                }
            }
        }
        previous = c;
        ++index;
        ++p;
    }
}

inline void ui_enable_celsius_marker(lv_obj_t *label)
{
    if (label) {
        lv_obj_add_event_cb(label, ui_celsius_marker_draw, LV_EVENT_DRAW_MAIN_END, nullptr);
    }
}
