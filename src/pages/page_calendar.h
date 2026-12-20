#pragma once

#include "../core/ipage.h"
#include <lvgl.h>

class PageCalendar : public IPage {
public:
    PageCalendar();
    void setup();
    void render(const DataContext& ctx) override;
    uint32_t refreshInterval() const override { return 1000; }

private:
    lv_obj_t* canvas_;
    lv_color_t* canvas_buf_;
    int last_month_key_;
    int last_day_;
};