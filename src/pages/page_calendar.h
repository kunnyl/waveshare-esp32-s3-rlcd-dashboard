#pragma once

#include "../core/ipage.h"
#include "../core/canvas_buffer.h"
#include <lvgl.h>

class PageCalendar : public IPage {
public:
    PageCalendar();
    bool setup(lv_obj_t* screen) override;
    void teardown(lv_obj_t* screen) override;
    void render(const DataContext& ctx) override;
    uint32_t refreshInterval() const override { return 1000; }

private:
    lv_obj_t* screen_;
    lv_obj_t* canvas_;
    CanvasBuffer canvas_buf_;
    int last_month_key_;
    int last_day_;
};