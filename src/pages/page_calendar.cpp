#include "page_calendar.h"
#include "../hal/top_bar.h"
#include "../core/mem_baseline.h"
#include "../utils/cal_layout.h"
#include "../utils/cal_lunar.h"
#include "../assets/lv_font_custom.h"
#include <lvgl.h>
#include <cstring>
#include <cstdio>

namespace {

constexpr int kScreenW = 400;
constexpr int kScreenH = 300;
constexpr int kTopBarH = 22;
constexpr int kSepH = 2;
constexpr int kCanvasX = 0;
constexpr int kCanvasY = kTopBarH + kSepH;
constexpr int kCanvasW = kScreenW;
constexpr int kCanvasH = kScreenH - kCanvasY;

constexpr int kCalHeaderY = 2;
constexpr int kCalHeaderH = 20;
constexpr int kCalCellY = kCalHeaderY + kCalHeaderH + 2;
constexpr int kCalCellH = (kCanvasH - kCalCellY - 2) / kCalVisibleRows;
constexpr int kCalCellW = kCanvasW / kCalWeekdays;
constexpr int kCalSunCol = 0;
constexpr int kCalSatCol = kCalWeekdays - 1;

constexpr int kCellFontH = 14;
constexpr int kSubFontH = 16;
constexpr int kTextGap = 2;
constexpr int kTextTotalH = kCellFontH + kTextGap + kSubFontH;
constexpr int kDayTextY = (kCalCellH - kTextTotalH) / 2;
constexpr int kSubTextY = kDayTextY + kCellFontH + kTextGap;

constexpr int kTodayPadX = 3;
constexpr int kTodayPadTop = 2;
constexpr int kTodayPadBottom = 2;
constexpr int kTodayRadius = 6;
constexpr int kTodayBoxTop = kDayTextY - kTodayPadTop;
constexpr int kTodayBoxBottom = kSubTextY + kSubFontH + kTodayPadBottom;

constexpr const char* kWeekdays[] = {"日","一","二","三","四","五","六"};

}

static void fill_rect(lv_obj_t* canvas, int x, int y, int rw, int rh, lv_color_t c) {
    for (int yy = y; yy < y + rh; yy++)
        for (int xx = x; xx < x + rw; xx++)
            lv_canvas_set_px(canvas, xx, yy, c, LV_OPA_COVER);
}

static void dot_rect(lv_obj_t* canvas, int x, int y, int rw, int rh) {
    const int ys = 3, xs = 4;
    for (int yy = y; yy < y + rh; yy += ys)
        for (int xx = x; xx < x + rw; xx += xs)
            lv_canvas_set_px(canvas, xx, yy, lv_color_black(), LV_OPA_COVER);
    int r = x + rw - 1, b = y + rh - 1;
    for (int yy = y; yy <= b; yy += ys) lv_canvas_set_px(canvas, r, yy, lv_color_black(), LV_OPA_COVER);
    for (int xx = x; xx <= r; xx += xs) lv_canvas_set_px(canvas, xx, b, lv_color_black(), LV_OPA_COVER);
}

static void fill_round_rect(lv_obj_t* canvas, int x, int y, int rw, int rh, int r, lv_color_t c) {
    int r2 = r * r;
    for (int yy = 0; yy < rh; yy++) {
        for (int xx = 0; xx < rw; xx++) {
            int dx = 0;
            if (xx < r) dx = r - xx;
            else if (xx >= rw - r) dx = xx - (rw - r - 1);
            int dy = 0;
            if (yy < r) dy = r - yy;
            else if (yy >= rh - r) dy = yy - (rh - r - 1);
            if (dx == 0 || dy == 0 || dx * dx + dy * dy <= r2)
                lv_canvas_set_px(canvas, x + xx, y + yy, c, LV_OPA_COVER);
        }
    }
}

static void draw_text(lv_obj_t* canvas, const char* text, int x, int y, int w,
                      lv_color_t color, const lv_font_t* font, lv_text_align_t align) {
    lv_layer_t layer;
    lv_canvas_init_layer(canvas, &layer);

    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.color = color;
    dsc.font = font;
    dsc.align = align;
    dsc.text = text;

    lv_area_t coords;
    coords.x1 = x;
    coords.y1 = y;
    coords.x2 = x + w - 1;
    coords.y2 = y + 32;

    lv_draw_label(&layer, &dsc, &coords);
    lv_canvas_finish_layer(canvas, &layer);
}

static void draw_header(lv_obj_t* canvas) {
    for (int col = 0; col < kCalWeekdays; col++) {
        int x = col * kCalCellW;
        bool black_bg = (col == kCalSunCol || col == kCalSatCol);
        fill_rect(canvas, x, kCalHeaderY, kCalCellW, kCalHeaderH,
                  black_bg ? lv_color_black() : lv_color_white());
        if (!black_bg) {
            dot_rect(canvas, x, kCalHeaderY, kCalCellW, kCalHeaderH);
        }
        draw_text(canvas, kWeekdays[col], x, kCalHeaderY + 2, kCalCellW,
                  black_bg ? lv_color_white() : lv_color_black(),
                  &zh_font_16, LV_TEXT_ALIGN_CENTER);
    }
}

static void draw_cells(lv_obj_t* canvas, const struct tm& local) {
    int year = local.tm_year + 1900;
    int month = local.tm_mon + 1;
    int today = local.tm_mday;
    int first_wd = cal_first_weekday(year, month);
    int days = cal_days_in_month(year, month);

    CalendarMonthLayout layout = {};
    if (!cal_calculate_layout(first_wd, days, today, &layout)) return;

    for (int day = 1; day <= days; day++) {
        int row = -1, col = -1;
        if (!cal_day_position(layout, day, &row, &col)) continue;
        int cx = col * kCalCellW;
        int cy = kCalCellY + row * kCalCellH;
        bool is_today = (day == today);

        if (is_today) {
            fill_round_rect(canvas,
                cx + kTodayPadX, cy + kTodayBoxTop,
                kCalCellW - kTodayPadX * 2, kTodayBoxBottom - kTodayBoxTop,
                kTodayRadius, lv_color_black());
        }

        char day_text[4] = {};
        cal_format_day_text(day_text, sizeof(day_text), day);
        draw_text(canvas, day_text, cx, cy + kDayTextY, kCalCellW,
                  is_today ? lv_color_white() : lv_color_black(),
                  &lv_font_montserrat_14, LV_TEXT_ALIGN_CENTER);

        struct tm d_tm = local;
        d_tm.tm_mday = day;
        d_tm.tm_hour = 12;
        d_tm.tm_min = 0; d_tm.tm_sec = 0;
        mktime(&d_tm);
        CalDayInfo info = {};
        cal_day_info(d_tm, &info);

        draw_text(canvas, info.subtext, cx, cy + kSubTextY, kCalCellW,
                  is_today ? lv_color_white() : lv_color_black(),
                  &zh_font_16, LV_TEXT_ALIGN_CENTER);
    }
}

PageCalendar::PageCalendar()
    : screen_(nullptr), canvas_(nullptr), canvas_buf_(), last_month_key_(-1), last_day_(-1) {}

bool PageCalendar::setup(lv_obj_t* screen) {
    if (!screen) return false;
    if (screen_) return screen_ == screen;
    screen_ = screen;

    if (!canvasBufferAlloc(&canvas_buf_, kCanvasW, kCanvasH,
                           LV_COLOR_FORMAT_RGB565, "calendar_main")) {
        Serial.println("[Cal] canvas buffer alloc failed");
        return false;
    }

    if (!TopBar::create(screen, TopBar::kWeather)) {
        return false;
    }

    canvas_ = lv_canvas_create(screen);
    if (!canvas_) {
        return false;
    }
    lv_canvas_set_buffer(canvas_, canvas_buf_.data, kCanvasW, kCanvasH, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(canvas_, kCanvasX, kCanvasY);
    lv_canvas_fill_bg(canvas_, lv_color_white(), LV_OPA_COVER);
    return true;
}

void PageCalendar::teardown(lv_obj_t* screen) {
    if (!screen || screen != screen_) return;
    canvasBufferRelease(&canvas_, &canvas_buf_);
    TopBar::destroy(screen);
    screen_ = nullptr;
    last_month_key_ = -1;
    last_day_ = -1;
}

void PageCalendar::render(const DataContext& ctx) {
    if (!screen_ || !canvas_) return;

    TopBar::update(ctx);

    int mk = cal_month_key(ctx.local);
    if (mk != last_month_key_ || ctx.local.tm_mday != last_day_) {
        last_month_key_ = mk;
        last_day_ = ctx.local.tm_mday;

        lv_canvas_fill_bg(canvas_, lv_color_white(), LV_OPA_COVER);
        draw_header(canvas_);
        draw_cells(canvas_, ctx.local);
        lv_obj_invalidate(canvas_);
    }
}