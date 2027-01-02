#pragma once

#include "../core/ipage.h"
#include "../hal/display.h"

class PageSynology : public IPage {
public:
    PageSynology();
    bool setup(lv_obj_t* screen) override;
    void teardown(lv_obj_t* screen) override;
    void render(const DataContext& ctx) override;
    uint32_t refreshInterval() const override { return 3000; }
    bool isMonitoringPage() const override { return true; }

private:
    bool _setupDone = false;
};