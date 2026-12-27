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
    bool force = false;
    if (pages[activeIdx]->isPvePage()) {
        if (ctx.pve.dirty) {
            ctx.pve.dirty = false;
            force = true;
        }
    } else if (pages[activeIdx]->isMonitoringPage() && ctx.nas.dirty) {
        ctx.nas.dirty = false;
        force = true;
    }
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
    ctx.pve.dirty = true;
    Serial.printf("[PageMgr] nextPage t=%lu -> page %d", millis(), activeIdx);
    bool isPve = pages[activeIdx]->isPvePage();
    bool isSyno = pages[activeIdx]->isMonitoringPage() && !isPve;
    if (isSyno) app_event_group_set_bits(kSynoPageVisibleBit);
    else        app_event_group_clear_bits(kSynoPageVisibleBit);
    if (isPve)  app_event_group_set_bits(kPvePageVisibleBit);
    else        app_event_group_clear_bits(kPvePageVisibleBit);
    Serial.printf("[PageMgr] Switched to page %d syno=%d pve=%d\n", activeIdx, isSyno, isPve);
}

IPage* PageManager::currentPage() {
    if (activeIdx < (int)pages.size()) return pages[activeIdx];
    return nullptr;
}

int PageManager::currentIndex() { return activeIdx; }
int PageManager::pageCount() { return (int)pages.size(); }