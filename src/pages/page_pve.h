#pragma once

#include "../core/ipage.h"

class PagePVE : public IPage {
public:
    PagePVE();
    void setup();
    void render(const DataContext& ctx) override;
    uint32_t refreshInterval() const override { return 5000; }
    bool isPvePage() const override { return true; }

private:
    bool _setupDone = false;
};
