#pragma once

#include "../core/ipage.h"

class PageWeather : public IPage {
public:
    PageWeather() = default;
    void setup();
    void render(const DataContext& ctx) override;
    uint32_t refreshInterval() const override { return 1000; }
    bool needsDataRefresh() const override { return false; }
};