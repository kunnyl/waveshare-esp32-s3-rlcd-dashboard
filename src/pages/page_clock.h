#pragma once

#include "../core/ipage.h"
#include "../hal/display.h"

class PageClock : public IPage {
public:
    PageClock(Display& d);
    void setup();
    void render(const DataContext& ctx) override;
    uint32_t refreshInterval() const override { return 1000; }

private:
    Display& display;
};