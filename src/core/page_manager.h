#pragma once

#include "ipage.h"
#include "data_context.h"
#include <vector>
#include <lvgl.h>

class PageManager {
public:
    PageManager();
    void registerPage(IPage* page);
    void begin();
    void update(DataContext& ctx);
    void nextPage(DataContext& ctx);
    IPage* currentPage();
    int currentIndex();
    int pageCount();

private:
    bool ensureScreen(int idx);

    std::vector<IPage*> pages;
    std::vector<lv_obj_t*> screens;
    int activeIdx;
    uint32_t lastRenderMs;
};