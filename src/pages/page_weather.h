#pragma once

#include <stdint.h>
#include "../core/ipage.h"

class PageWeather : public IPage {
public:
    PageWeather() = default;
    bool setup(lv_obj_t* screen) override;
    void teardown(lv_obj_t* screen) override;
    void render(const DataContext& ctx) override;
    uint32_t refreshInterval() const override { return 1000; }
    bool needsDataRefresh() const override { return false; }

private:
    uint32_t last_version_ = UINT32_MAX;
    char sr_today_[16] = {};
    char ss_today_[16] = {};
    char sr_tomorrow_[16] = {};
};