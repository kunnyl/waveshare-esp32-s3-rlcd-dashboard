#pragma once

#include "../core/data_context.h"
#include "../core/canvas_buffer.h"
#include <lvgl.h>

namespace TopBar {

constexpr int kHeight = 22;

enum : uint8_t {
    kElemFullDate  = 1 << 0,
    kElemShortDate = 1 << 1,
    kElemWeekday   = 1 << 2,
    kElemLunar     = 1 << 3,
    kElemTime      = 1 << 4,
    kElemWifi      = 1 << 5,
    kElemBattery   = 1 << 6,
};

constexpr uint8_t kDefault = kElemFullDate | kElemWeekday | kElemLunar | kElemWifi | kElemBattery;
constexpr uint8_t kWeather = kElemTime | kElemShortDate | kElemWeekday | kElemWifi | kElemBattery;

struct Widgets {
    uint8_t mask = 0;
    lv_obj_t* lbl_time = nullptr;
    lv_obj_t* lbl_full_date = nullptr;
    lv_obj_t* lbl_short_date = nullptr;
    lv_obj_t* lbl_weekday = nullptr;
    lv_obj_t* lbl_lunar = nullptr;
    lv_obj_t* wifi_icon_canvas = nullptr;
    CanvasBuffer wifi_icon_buf;
    lv_obj_t* battery_frame = nullptr;
    lv_obj_t* battery_tip = nullptr;
    lv_obj_t* battery_segments[5] = {};
    lv_obj_t* line_top = nullptr;
};

bool create(lv_obj_t* screen, uint8_t mask = kDefault);
void destroy(lv_obj_t* screen);
void update(const DataContext& ctx);

} // namespace TopBar