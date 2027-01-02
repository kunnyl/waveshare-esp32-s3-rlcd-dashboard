#include "page_clock.h"
#include <Arduino.h>
#include <include/lvgl/widgets/lv_canvas.h>
#include "../hal/dseg_render.h"
#include "../hal/ui_celsius_marker.h"
#include "../hal/top_bar.h"
#include "../assets/ui_icons.h"
#include "../core/mem_baseline.h"
#include "../core/canvas_buffer.h"

extern lv_font_t zh_font_16;
extern lv_font_t qweather_icons_36;

PageClock::PageClock(Display& d) : display(d), last_weather_version_(UINT32_MAX) {}

static lv_obj_t* s_screen = nullptr;
static lv_obj_t* s_time_canvas = nullptr;
static lv_obj_t* s_sec_canvas = nullptr;
static lv_obj_t* s_line_bottom = nullptr;
static lv_obj_t* s_divider_1 = nullptr;
static lv_obj_t* s_divider_2 = nullptr;
static lv_obj_t* s_lbl_city = nullptr;
static lv_obj_t* s_lbl_range = nullptr;
static lv_obj_t* s_lbl_weather_icon = nullptr;
static lv_obj_t* s_lbl_weather_desc = nullptr;
static lv_obj_t* s_lbl_t_title = nullptr;
static lv_obj_t* s_temp_icon_canvas = nullptr;
static lv_obj_t* s_lbl_temp = nullptr;
static lv_obj_t* s_lbl_h_title = nullptr;
static lv_obj_t* s_humi_icon_canvas = nullptr;
static lv_obj_t* s_lbl_humi = nullptr;

static CanvasBuffer s_time_buf;
static CanvasBuffer s_sec_buf;
static CanvasBuffer s_temp_icon_buf;
static CanvasBuffer s_humi_icon_buf;

static int s_time_cx = 0;
static int s_time_cy = 0;
static int s_time_baseline_in = 0;
static int s_sec_cx = 0;
static int s_sec_cy = 0;
static int s_sec_baseline_in = 0;

static int s_col_x[3] = {0, 0, 0};
static int s_col_w = 0;
static int s_panel_top = 0;
static int s_row_split_y = 0;

static uint32_t weather_icon_codepoint(const char* code) {
    if (!code || code[0] == '\0') return 0xF146;
    int icon = atoi(code);
    if (icon >= 100 && icon <= 104) return 0xF101 + (icon - 100);
    if (icon >= 150 && icon <= 153) return 0xF106 + (icon - 150);
    if (icon >= 300 && icon <= 318) return 0xF10A + (icon - 300);
    if (icon >= 350 && icon <= 351) return 0xF11D + (icon - 350);
    if (icon == 399) return 0xF11F;
    if (icon >= 400 && icon <= 410) return 0xF120 + (icon - 400);
    if (icon >= 456 && icon <= 457) return 0xF12B + (icon - 456);
    if (icon == 499) return 0xF12D;
    if (icon >= 500 && icon <= 504) return 0xF12E + (icon - 500);
    if (icon >= 507 && icon <= 515) return 0xF133 + (icon - 507);
    if (icon >= 800 && icon <= 807) return 0xF13C + (icon - 800);
    if (icon == 900) return 0xF144;
    if (icon == 901) return 0xF145;
    if (icon == 9999) return 0xF1CB;
    return 0xF146;
}

static void weather_icon_utf8(char out[5], uint32_t cp) {
    if (cp <= 0x7F) { out[0] = (char)cp; out[1] = 0; return; }
    if (cp <= 0x7FF) { out[0] = (char)(0xC0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 0x3F)); out[2] = 0; return; }
    if (cp <= 0xFFFF) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        out[3] = 0; return;
    }
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    out[4] = 0;
}

bool PageClock::setup(lv_obj_t* screen) {
    if (!screen) return false;
    if (s_screen) return s_screen == screen;
    s_screen = screen;

    // Allocate all canvas buffers before building LVGL objects so a failure
    // can be rolled back without leaving a half-built page.
    const int timeCW = 300;
    const int timeCH = 92;
    const int secCW = 70;
    const int secCH = 40;
    if (!canvasBufferAlloc(&s_time_buf, timeCW, timeCH, LV_COLOR_FORMAT_RGB565, "clock_time") ||
        !canvasBufferAlloc(&s_sec_buf, secCW, secCH, LV_COLOR_FORMAT_RGB565, "clock_sec") ||
        !canvasBufferAlloc(&s_temp_icon_buf, TEMP_ICON_WIDTH, TEMP_ICON_HEIGHT,
                           LV_COLOR_FORMAT_RGB565, "clock_temp_icon") ||
        !canvasBufferAlloc(&s_humi_icon_buf, HUMI_ICON_WIDTH, HUMI_ICON_HEIGHT,
                           LV_COLOR_FORMAT_RGB565, "clock_humi_icon")) {
        return false;
    }

    lv_obj_set_style_bg_color(s_screen, lv_color_white(), 0);
    lv_obj_set_style_text_color(s_screen, lv_color_black(), 0);
    lv_obj_set_style_pad_all(s_screen, 0, 0);
    lv_obj_set_style_border_width(s_screen, 0, 0);

    if (!TopBar::create(s_screen, TopBar::kDefault)) {
        return false;
    }

    const int topBarH = TopBar::kHeight;

    // === CLOCK AREA (keep original height, center digits) ===
    // DSEG84 advance_height=92, DSEG36 advance_height=40
    const int clockGap = 20;
    const int totalCW = timeCW + clockGap + secCW;
    s_time_cx = (Display::WIDTH - totalCW) / 2;
    s_sec_cx = s_time_cx + timeCW + clockGap;

    const int clockAreaTop = topBarH + 1;       // 23
    const int clockAreaBottom = 200;
    const int clockAreaH = clockAreaBottom - clockAreaTop;  // 177

    s_time_cy = clockAreaTop + (clockAreaH - timeCH) / 2;   // 23 + (177-92)/2 = 65
    s_time_baseline_in = timeCH;  // 92, glyph top = 92-84 = 8

    s_sec_baseline_in = secCH;    // 40, glyph top = 40-36 = 4
    s_sec_cy = s_time_cy + timeCH - secCH;  // 65 + 92 - 40 = 117

    Serial.printf("[Clock] time_cx=%d cy=%d bl=%d sec_cx=%d cy=%d bl=%d\n",
        s_time_cx, s_time_cy, s_time_baseline_in,
        s_sec_cx, s_sec_cy, s_sec_baseline_in);

    s_time_canvas = lv_canvas_create(s_screen);
    if (!s_time_canvas) { return false; }
    lv_canvas_set_buffer(s_time_canvas, s_time_buf.data, timeCW, timeCH, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(s_time_canvas, s_time_cx, s_time_cy);

    s_sec_canvas = lv_canvas_create(s_screen);
    if (!s_sec_canvas) { return false; }
    lv_canvas_set_buffer(s_sec_canvas, s_sec_buf.data, secCW, secCH, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(s_sec_canvas, s_sec_cx, s_sec_cy);

    s_line_bottom = lv_obj_create(s_screen);
    lv_obj_set_size(s_line_bottom, Display::WIDTH, 2);
    lv_obj_set_pos(s_line_bottom, 0, clockAreaBottom);
    lv_obj_set_style_bg_color(s_line_bottom, lv_color_black(), 0);
    lv_obj_set_style_pad_all(s_line_bottom, 0, 0);
    lv_obj_set_style_border_width(s_line_bottom, 0, 0);

    // === INFO PANEL - 3 cols (exact 1/3) x 2 rows (1:1.5) ===
    const int panelY = clockAreaBottom + 2;   // 202
    const int panelH = Display::HEIGHT - panelY - 2;   // 96
    const int div_w = 2;
    const int colW = (Display::WIDTH - div_w * 2) / 3;  // (400-4)/3 = 132 exact!

    s_col_w = colW;
    s_panel_top = panelY;
    s_row_split_y = panelY + panelH * 2 / 5;   // 202 + 38 = 240  (row0:row1 = 2:3 = 1:1.5)
    s_col_x[0] = 0;
    s_col_x[1] = colW + div_w;                  // 134
    s_col_x[2] = colW * 2 + div_w * 2;          // 268

    s_divider_1 = lv_obj_create(s_screen);
    lv_obj_set_size(s_divider_1, div_w, panelH);
    lv_obj_set_pos(s_divider_1, colW, panelY);            // 132
    lv_obj_set_style_bg_color(s_divider_1, lv_color_black(), 0);
    lv_obj_set_style_pad_all(s_divider_1, 0, 0);
    lv_obj_set_style_border_width(s_divider_1, 0, 0);

    s_divider_2 = lv_obj_create(s_screen);
    lv_obj_set_size(s_divider_2, div_w, panelH);
    lv_obj_set_pos(s_divider_2, colW * 2 + div_w, panelY); // 266
    lv_obj_set_style_bg_color(s_divider_2, lv_color_black(), 0);
    lv_obj_set_style_pad_all(s_divider_2, 0, 0);
    lv_obj_set_style_border_width(s_divider_2, 0, 0);

    // Weather col (col 0): row0=城市+温度范围, row1=icon+desc
    s_lbl_city = lv_label_create(s_screen);
    lv_obj_set_style_text_font(s_lbl_city, &zh_font_16, 0);
    lv_obj_set_style_text_align(s_lbl_city, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_lbl_city, "--");

    s_lbl_range = lv_label_create(s_screen);
    lv_obj_set_style_text_font(s_lbl_range, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_align(s_lbl_range, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_lbl_range, "");
    ui_enable_celsius_marker(s_lbl_range);
    lv_obj_set_hidden(s_lbl_range, true);

    s_lbl_weather_icon = lv_label_create(s_screen);
    lv_obj_set_style_text_font(s_lbl_weather_icon, &qweather_icons_36, 0);
    lv_obj_set_style_text_align(s_lbl_weather_icon, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_border_width(s_lbl_weather_icon, 0, 0);
    lv_obj_set_style_pad_all(s_lbl_weather_icon, 0, 0);
    lv_obj_set_size(s_lbl_weather_icon, 36, 36);
    lv_obj_set_hidden(s_lbl_weather_icon, true);

    s_lbl_weather_desc = lv_label_create(s_screen);
    lv_obj_set_style_text_font(s_lbl_weather_desc, &zh_font_16, 0);
    lv_obj_set_style_text_align(s_lbl_weather_desc, LV_TEXT_ALIGN_CENTER, 0);

    // Temp col (col 1): row0=标题, row1=icon+数值
    s_lbl_t_title = lv_label_create(s_screen);
    lv_obj_set_style_text_font(s_lbl_t_title, &zh_font_16, 0);
    lv_obj_set_style_text_align(s_lbl_t_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_lbl_t_title, "温度");

    s_temp_icon_canvas = lv_canvas_create(s_screen);
    if (!s_temp_icon_canvas) { return false; }
    lv_canvas_set_buffer(s_temp_icon_canvas, s_temp_icon_buf.data,
                         TEMP_ICON_WIDTH, TEMP_ICON_HEIGHT, LV_COLOR_FORMAT_RGB565);

    s_lbl_temp = lv_label_create(s_screen);
    lv_obj_set_style_text_font(s_lbl_temp, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_align(s_lbl_temp, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_text(s_lbl_temp, "--.- C");
    ui_enable_celsius_marker(s_lbl_temp);

    // Hum col (col 2): row0=标题, row1=icon+数值
    s_lbl_h_title = lv_label_create(s_screen);
    lv_obj_set_style_text_font(s_lbl_h_title, &zh_font_16, 0);
    lv_obj_set_style_text_align(s_lbl_h_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_lbl_h_title, "湿度");

    s_humi_icon_canvas = lv_canvas_create(s_screen);
    if (!s_humi_icon_canvas) { return false; }
    lv_canvas_set_buffer(s_humi_icon_canvas, s_humi_icon_buf.data,
                         HUMI_ICON_WIDTH, HUMI_ICON_HEIGHT, LV_COLOR_FORMAT_RGB565);

    s_lbl_humi = lv_label_create(s_screen);
    lv_obj_set_style_text_font(s_lbl_humi, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_align(s_lbl_humi, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_text(s_lbl_humi, "--%");
    return true;
}

void PageClock::teardown(lv_obj_t* screen) {
    if (!screen || screen != s_screen) return;
    canvasBufferRelease(&s_time_canvas, &s_time_buf);
    canvasBufferRelease(&s_sec_canvas, &s_sec_buf);
    canvasBufferRelease(&s_temp_icon_canvas, &s_temp_icon_buf);
    canvasBufferRelease(&s_humi_icon_canvas, &s_humi_icon_buf);
    TopBar::destroy(screen);
    s_screen = nullptr;
    s_line_bottom = nullptr;
    s_divider_1 = nullptr;
    s_divider_2 = nullptr;
    s_lbl_city = nullptr;
    s_lbl_range = nullptr;
    s_lbl_weather_icon = nullptr;
    s_lbl_weather_desc = nullptr;
    s_lbl_t_title = nullptr;
    s_lbl_temp = nullptr;
    s_lbl_h_title = nullptr;
    s_lbl_humi = nullptr;
    last_weather_version_ = UINT32_MAX;
}

void PageClock::render(const DataContext& ctx) {
    if (!s_screen) return;

    TopBar::update(ctx);

    char buf[64];

    if (s_time_canvas) {
        lv_canvas_fill_bg(s_time_canvas, lv_color_white(), LV_OPA_COVER);
        snprintf(buf, sizeof(buf), "%02d:%02d", ctx.local.tm_hour, ctx.local.tm_min);
        draw_dseg_text(s_time_canvas, kDSEG84Font, buf, 0, s_time_baseline_in);
        lv_obj_invalidate(s_time_canvas);
    }

    if (s_sec_canvas) {
        lv_canvas_fill_bg(s_sec_canvas, lv_color_white(), LV_OPA_COVER);
        snprintf(buf, sizeof(buf), "%02d", ctx.local.tm_sec);
        draw_dseg_text(s_sec_canvas, kDSEG36Font, buf, 0, s_sec_baseline_in);
        lv_obj_invalidate(s_sec_canvas);
    }

    const int colW = s_col_w;
    const int row0H = s_row_split_y - s_panel_top;
    const int row1H = s_panel_top + (Display::HEIGHT - s_panel_top - 2) - s_row_split_y;
    const int row1Mid = s_row_split_y + row1H / 2;

    // === Weather section — text only when weatherVersion changes, layout every frame ===
    bool weatherChanged = (ctx.weatherVersion != last_weather_version_);
    if (weatherChanged) last_weather_version_ = ctx.weatherVersion;

    if (weatherChanged) {
        bool hasIcon = ctx.weatherValid && ctx.weatherIcon[0];
        if (hasIcon) {
            char utf8[5];
            weather_icon_utf8(utf8, weather_icon_codepoint(ctx.weatherIcon));
            lv_label_set_text(s_lbl_weather_icon, utf8);
            lv_obj_set_hidden(s_lbl_weather_icon, false);
        } else {
            lv_label_set_text(s_lbl_weather_icon, "");
            lv_obj_set_hidden(s_lbl_weather_icon, true);
        }

        if (ctx.weatherCity[0]) {
            lv_label_set_text(s_lbl_city, ctx.weatherCity);
        } else {
            lv_label_set_text(s_lbl_city, "--");
        }

        if (ctx.weatherTempMax != 0.0f || ctx.weatherTempMin != 0.0f) {
            snprintf(buf, sizeof(buf), "%.0f C/%.0f C",
                ctx.weatherTempMin, ctx.weatherTempMax);
            lv_label_set_text(s_lbl_range, buf);
            lv_obj_set_hidden(s_lbl_range, false);
        } else {
            lv_label_set_text(s_lbl_range, "");
            lv_obj_set_hidden(s_lbl_range, true);
        }

        if (ctx.weatherDesc[0]) {
            lv_label_set_text(s_lbl_weather_desc, ctx.weatherDesc);
            lv_obj_set_hidden(s_lbl_weather_desc, false);
        } else {
            lv_label_set_text(s_lbl_weather_desc, "--");
            lv_obj_set_hidden(s_lbl_weather_desc, false);
        }
    }

    // Weather col row0: 城市 + 温度范围 组合居中 (每次都对齐)
    lv_obj_refr_size(s_lbl_city);
    lv_obj_refr_size(s_lbl_range);
    int cityW = lv_obj_get_width(s_lbl_city);
    int rangeW = lv_obj_get_width(s_lbl_range);
    int gap = (rangeW > 0) ? 4 : 0;
    int totalW = cityW + gap + rangeW;
    int startX = s_col_x[0] + (colW - totalW) / 2;
    int row0Y = s_panel_top + row0H / 2 - 8;
    lv_obj_set_pos(s_lbl_city, startX, row0Y);
    if (rangeW > 0) {
        lv_obj_set_pos(s_lbl_range, startX + cityW + gap, row0Y);
    } else {
        lv_obj_set_pos(s_lbl_range, startX + cityW, row0Y);
    }

    // Weather col row1: desc(16px) + icon(36px) 垂直居中对齐 (每次都对齐)
    lv_obj_refr_size(s_lbl_weather_desc);
    int descW = lv_obj_get_width(s_lbl_weather_desc);
    int iconW = (ctx.weatherValid && ctx.weatherIcon[0]) ? 36 : 0;
    int weatherRow1W = descW + (iconW > 0 ? 6 + iconW : 0);
    int wx1 = s_col_x[0] + (colW - weatherRow1W) / 2;
    if (iconW > 0) {
        lv_obj_set_pos(s_lbl_weather_desc, wx1, row1Mid - 8);
        lv_obj_set_pos(s_lbl_weather_icon, wx1 + descW + 6, row1Mid - 18);
    } else {
        lv_obj_set_pos(s_lbl_weather_desc, wx1, row1Mid - 8);
    }

    // Titles + indoor sensor values — update every second
    lv_obj_refr_size(s_lbl_t_title);
    lv_obj_set_pos(s_lbl_t_title,
                   s_col_x[1] + (colW - lv_obj_get_width(s_lbl_t_title)) / 2,
                   s_panel_top + row0H / 2 - 8);

    lv_obj_refr_size(s_lbl_h_title);
    lv_obj_set_pos(s_lbl_h_title,
                   s_col_x[2] + (colW - lv_obj_get_width(s_lbl_h_title)) / 2,
                   s_panel_top + row0H / 2 - 8);

    snprintf(buf, sizeof(buf), "%.1f C", ctx.indoorTemp);
    lv_label_set_text(s_lbl_temp, buf);
    lv_obj_refr_size(s_lbl_temp);
    int tempLblW = lv_obj_get_width(s_lbl_temp);
    int tempRow1W = TEMP_ICON_WIDTH + 6 + tempLblW;
    int tempX = s_col_x[1] + (colW - tempRow1W) / 2;
    int tempY = row1Mid - TEMP_ICON_HEIGHT / 2;
    if (s_temp_icon_canvas) lv_obj_set_pos(s_temp_icon_canvas, tempX, tempY);
    lv_obj_set_pos(s_lbl_temp, tempX + TEMP_ICON_WIDTH + 6, row1Mid - 12);

    snprintf(buf, sizeof(buf), "%.0f%%", ctx.indoorHumid);
    lv_label_set_text(s_lbl_humi, buf);
    lv_obj_refr_size(s_lbl_humi);
    int humLblW = lv_obj_get_width(s_lbl_humi);
    int humRow1W = HUMI_ICON_WIDTH + 6 + humLblW;
    int humX = s_col_x[2] + (colW - humRow1W) / 2;
    int humY = row1Mid - HUMI_ICON_HEIGHT / 2;
    if (s_humi_icon_canvas) lv_obj_set_pos(s_humi_icon_canvas, humX, humY);
    lv_obj_set_pos(s_lbl_humi, humX + HUMI_ICON_WIDTH + 6, row1Mid - 12);

    if (s_temp_icon_canvas) {
        lv_canvas_fill_bg(s_temp_icon_canvas, lv_color_white(), LV_OPA_COVER);
        draw_bitmap(s_temp_icon_canvas, temp_icon_bits,
                    TEMP_ICON_WIDTH, TEMP_ICON_HEIGHT, TEMP_ICON_BYTES_PER_ROW, 0, 0);
        lv_obj_invalidate(s_temp_icon_canvas);
    }

    if (s_humi_icon_canvas) {
        lv_canvas_fill_bg(s_humi_icon_canvas, lv_color_white(), LV_OPA_COVER);
        draw_bitmap(s_humi_icon_canvas, humi_icon_bits,
                    HUMI_ICON_WIDTH, HUMI_ICON_HEIGHT, HUMI_ICON_BYTES_PER_ROW, 0, 0);
        lv_obj_invalidate(s_humi_icon_canvas);
    }
}