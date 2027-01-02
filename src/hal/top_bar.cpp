#include "top_bar.h"
#include "display.h"
#include "dseg_render.h"
#include "../assets/ui_icons.h"
#include <Arduino.h>

extern lv_font_t zh_font_16;

static constexpr int kBatterySegments = 5;
static constexpr int kElemGap = 10;
static constexpr int kLeftMargin = 14;
static constexpr int kTopY = 3;

static const char* kWeekCn[] = {"周日", "周一", "周二", "周三", "周四", "周五", "周六"};

namespace TopBar {

static Widgets* getWidgets(lv_obj_t* screen) {
    if (!screen) return nullptr;
    return static_cast<Widgets*>(lv_obj_get_user_data(screen));
}

static Widgets* getActiveWidgets() {
    return getWidgets(lv_screen_active());
}

static void layout_left_row(Widgets* w) {
    if (!w) return;
    lv_obj_t** elems[] = {
        &w->lbl_time, &w->lbl_full_date, &w->lbl_short_date, &w->lbl_weekday, &w->lbl_lunar
    };
    int x = kLeftMargin;
    for (auto* pp : elems) {
        if (!*pp) continue;
        lv_obj_refr_size(*pp);
        lv_obj_set_pos(*pp, x, kTopY);
        x += lv_obj_get_width(*pp) + kElemGap;
    }
}

bool create(lv_obj_t* screen, uint8_t mask) {
    if (!screen) return false;
    Widgets* existing = getWidgets(screen);
    if (existing) {
        if (existing->mask != mask) {
            Serial.printf("[TopBar] existing widgets mask=0x%02X request=0x%02X\n",
                          (unsigned)existing->mask, (unsigned)mask);
            return false;
        }
        return true;
    }
    Widgets* w = new Widgets();
    if (!w) {
        Serial.println("[TopBar] widgets alloc failed");
        return false;
    }
    w->mask = mask;
    lv_obj_set_user_data(screen, w);

    if (mask & kElemTime) {
        w->lbl_time = lv_label_create(screen);
        lv_obj_set_style_text_font(w->lbl_time, &zh_font_16, 0);
    }
    if (mask & kElemFullDate) {
        w->lbl_full_date = lv_label_create(screen);
        lv_obj_set_style_text_font(w->lbl_full_date, &zh_font_16, 0);
    }
    if (mask & kElemShortDate) {
        w->lbl_short_date = lv_label_create(screen);
        lv_obj_set_style_text_font(w->lbl_short_date, &zh_font_16, 0);
    }
    if (mask & kElemWeekday) {
        w->lbl_weekday = lv_label_create(screen);
        lv_obj_set_style_text_font(w->lbl_weekday, &zh_font_16, 0);
    }
    if (mask & kElemLunar) {
        w->lbl_lunar = lv_label_create(screen);
        lv_obj_set_style_text_font(w->lbl_lunar, &zh_font_16, 0);
    }

    int rightX = Display::WIDTH - 14;
    int batW = 34, batH = 16, batTipW = 3, batTipGap = 2;

    if (mask & kElemBattery) {
        const int batFrameBorder = 2;
        int batX = rightX - batW - batTipW - batTipGap;
        rightX = batX;

        w->battery_frame = lv_obj_create(screen);
        lv_obj_set_size(w->battery_frame, batW, batH);
        lv_obj_set_pos(w->battery_frame, batX, kTopY);
        lv_obj_set_style_radius(w->battery_frame, 2, 0);
        lv_obj_set_style_border_width(w->battery_frame, batFrameBorder, 0);
        lv_obj_set_style_border_color(w->battery_frame, lv_color_black(), 0);
        lv_obj_set_style_bg_color(w->battery_frame, lv_color_white(), 0);
        lv_obj_set_style_pad_all(w->battery_frame, 0, 0);

        w->battery_tip = lv_obj_create(screen);
        lv_obj_set_size(w->battery_tip, batTipW, 6);
        lv_obj_set_pos(w->battery_tip, batX + batW + batTipGap, kTopY + (batH - 6) / 2);
        lv_obj_set_style_radius(w->battery_tip, 1, 0);
        lv_obj_set_style_border_width(w->battery_tip, 0, 0);
        lv_obj_set_style_bg_color(w->battery_tip, lv_color_black(), 0);
        lv_obj_set_style_pad_all(w->battery_tip, 0, 0);

        const int innerX = batX + batFrameBorder;
        const int innerY = kTopY + batFrameBorder;
        const int innerW = batW - batFrameBorder * 2;
        const int innerH = batH - batFrameBorder * 2;
        const int segGap = 2;
        const int segW = (innerW - segGap * (kBatterySegments - 1)) / kBatterySegments;
        const int segH = innerH - 2;
        const int segY = innerY + 1;

        for (int i = 0; i < kBatterySegments; ++i) {
            w->battery_segments[i] = lv_obj_create(screen);
            lv_obj_set_size(w->battery_segments[i], segW, segH);
            lv_obj_set_pos(w->battery_segments[i], innerX + i * (segW + segGap), segY);
            lv_obj_set_style_radius(w->battery_segments[i], 1, 0);
            lv_obj_set_style_border_width(w->battery_segments[i], 0, 0);
            lv_obj_set_style_bg_color(w->battery_segments[i], lv_color_white(), 0);
            lv_obj_set_style_pad_all(w->battery_segments[i], 0, 0);
        }
    }

    if (mask & kElemWifi) {
        if (!w->wifi_icon_buf.valid() &&
            !canvasBufferAlloc(&w->wifi_icon_buf,
                               WIFI_STATUS_ICON_WIDTH, WIFI_STATUS_ICON_HEIGHT,
                               LV_COLOR_FORMAT_RGB565, "topbar_wifi")) {
            destroy(screen);
            return false;
        }
        w->wifi_icon_canvas = lv_canvas_create(screen);
        if (!w->wifi_icon_canvas) {
            destroy(screen);
            return false;
        }
        lv_canvas_set_buffer(w->wifi_icon_canvas, w->wifi_icon_buf.data,
                             WIFI_STATUS_ICON_WIDTH, WIFI_STATUS_ICON_HEIGHT, LV_COLOR_FORMAT_RGB565);
        const int wifiX = rightX - WIFI_STATUS_ICON_WIDTH - 6;
        const int wifiY = kTopY - (WIFI_STATUS_ICON_HEIGHT - batH) / 2;
        lv_obj_set_pos(w->wifi_icon_canvas, wifiX, wifiY);
    }

    w->line_top = lv_obj_create(screen);
    lv_obj_set_size(w->line_top, Display::WIDTH, 2);
    lv_obj_set_pos(w->line_top, 0, kHeight);
    lv_obj_set_style_bg_color(w->line_top, lv_color_black(), 0);
    lv_obj_set_style_pad_all(w->line_top, 0, 0);
    lv_obj_set_style_border_width(w->line_top, 0, 0);
    return true;
}

void destroy(lv_obj_t* screen) {
    if (!screen) return;
    Widgets* w = getWidgets(screen);
    if (!w) return;
    canvasBufferRelease(&w->wifi_icon_canvas, &w->wifi_icon_buf);
    delete w;
    lv_obj_set_user_data(screen, nullptr);
}

void update(const DataContext& ctx) {
    Widgets* w = getActiveWidgets();
    if (!w) return;

    char buf[64];
    if (w->lbl_time) {
        snprintf(buf, sizeof(buf), "%02d:%02d", ctx.local.tm_hour, ctx.local.tm_min);
        lv_label_set_text(w->lbl_time, buf);
    }
    if (w->lbl_full_date) {
        snprintf(buf, sizeof(buf), "%d年%02d月%02d日",
            ctx.local.tm_year + 1900, ctx.local.tm_mon + 1, ctx.local.tm_mday);
        lv_label_set_text(w->lbl_full_date, buf);
    }
    if (w->lbl_short_date) {
        snprintf(buf, sizeof(buf), "%02d月%02d日",
            ctx.local.tm_mon + 1, ctx.local.tm_mday);
        lv_label_set_text(w->lbl_short_date, buf);
    }
    if (w->lbl_weekday) {
        lv_label_set_text(w->lbl_weekday, kWeekCn[ctx.local.tm_wday]);
    }
    if (w->lbl_lunar) {
        lv_label_set_text(w->lbl_lunar, ctx.lunarDate[0] ? ctx.lunarDate : "--");
    }

    layout_left_row(w);

    if (w->wifi_icon_canvas) {
        lv_canvas_fill_bg(w->wifi_icon_canvas, lv_color_white(), LV_OPA_COVER);
        draw_bitmap(w->wifi_icon_canvas, wifi_status_icon_bits,
                    WIFI_STATUS_ICON_WIDTH, WIFI_STATUS_ICON_HEIGHT,
                    WIFI_STATUS_ICON_BYTES_PER_ROW, 0, 0);
        lv_obj_invalidate(w->wifi_icon_canvas);
    }

    if (w->battery_frame) {
        int filled = (ctx.batteryLevel + 19) / 20;
        if (filled < 0) filled = 0;
        if (filled > kBatterySegments) filled = kBatterySegments;
        for (int i = 0; i < kBatterySegments; ++i) {
            lv_obj_set_style_bg_color(
                w->battery_segments[i],
                i < filled ? lv_color_black() : lv_color_white(), 0);
        }
    }
}

} // namespace TopBar