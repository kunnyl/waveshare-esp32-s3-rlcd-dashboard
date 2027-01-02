#pragma once

#include <stdint.h>
#include "../core/ipage.h"
#include "../hal/display.h"

class PageClock : public IPage {
public:
    PageClock(Display& d);
    bool setup(lv_obj_t* screen) override;
    void teardown(lv_obj_t* screen) override;
    void render(const DataContext& ctx) override;
    uint32_t refreshInterval() const override { return 1000; }

private:
    Display& display;
    uint32_t last_weather_version_;
};