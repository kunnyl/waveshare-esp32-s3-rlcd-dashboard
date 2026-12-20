#include "page_manager.h"
#include "app_event_group.h"
#include <Arduino.h>

PageManager::PageManager()
    : activeIdx(0), lastRenderMs(0) {}

void PageManager::registerPage(IPage* page) {
    pages.push_back(page);
    lv_obj_t* scr = lv_obj_create(nullptr);
    lv_obj_set_size(scr, 400, 300);
    lv_obj_set_style_bg_color(scr, lv_color_white(), 0);
    lv_obj_set_style_text_color(scr, lv_color_black(), 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_border_width(scr, 0, 0);
    screens.push_back(scr);
}

void PageManager::begin() {
    activeIdx = 0;
    lastRenderMs = 0;
    if (!screens.empty()) {
        lv_screen_load(screens[0]);
    }
    Serial.printf("[PageMgr] Registered %d pages\n", (int)pages.size());
}

void PageManager::update(DataContext& ctx) {
    if (pages.empty()) return;
    bool force = (ctx.nas.dirty && pages[activeIdx]->isMonitoringPage());
    if (force) ctx.nas.dirty = false;
    uint32_t now = millis();
    uint32_t interval = pages[activeIdx]->refreshInterval();
    if (force || now - lastRenderMs >= interval) {
        lastRenderMs = now;
        pages[activeIdx]->render(ctx);
    }
}

void PageManager::nextPage(DataContext& ctx) {
    if (pages.empty()) return;
    activeIdx = (activeIdx + 1) % pages.size();
    if (activeIdx < (int)screens.size()) {
        lv_screen_load(screens[activeIdx]);
    }
    lastRenderMs = 0;
    ctx.nas.dirty = true;
    Serial.printf("[PageMgr] nextPage t=%lu -> page %d", millis(), activeIdx);
    bool isMonitor = pages[activeIdx]->isMonitoringPage();
    if (isMonitor) app_event_group_set_bits(kSynoPageVisibleBit);
    else           app_event_group_clear_bits(kSynoPageVisibleBit);
    Serial.printf("[PageMgr] Switched to page %d monitor=%d\n", activeIdx, isMonitor);
}

IPage* PageManager::currentPage() {
    if (activeIdx < (int)pages.size()) return pages[activeIdx];
    return nullptr;
}

int PageManager::currentIndex() { return activeIdx; }
int PageManager::pageCount() { return (int)pages.size(); }