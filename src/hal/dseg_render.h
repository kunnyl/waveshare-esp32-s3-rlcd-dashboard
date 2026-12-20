#pragma once
#include <lvgl.h>
#include "assets/dseg_digits.h"

int draw_dseg_text(lv_obj_t* canvas,
                   const DsegFont& font,
                   const char* text,
                   int cursor_x,
                   int baseline_y);

void draw_bitmap(lv_obj_t* canvas,
                 const uint8_t* bits,
                 int width,
                 int height,
                 int bytes_per_row,
                 int dest_x,
                 int dest_y,
                 lv_color_t color = lv_color_black());