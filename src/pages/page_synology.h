#pragma once

#include "../core/ipage.h"
#include "../hal/display.h"

class PageSynology : public IPage {
public:
    PageSynology();
    void setup();
    void render(const DataContext& ctx) override;
    uint32_t refreshInterval() const override { return 3000; }
    bool isMonitoringPage() const override { return true; }

private:
    bool _setupDone = false;
};