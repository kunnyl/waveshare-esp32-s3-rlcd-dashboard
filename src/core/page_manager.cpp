#include "page_manager.h"
#include "app_event_group.h"
#include "mem_baseline.h"
#include <Arduino.h>
#include <stdio.h>

namespace {

lv_obj_t* s_fallbackScreen = nullptr;

void showFallbackScreen() {
    if (s_fallbackScreen) {
        lv_screen_load(s_fallbackScreen);
        return;
    }
    lv_obj_t* scr = lv_obj_create(nullptr);
    if (!scr) return;
    lv_obj_set_size(scr, 400, 300);
    lv_obj_set_style_bg_color(scr, lv_color_white(), 0);
    lv_obj_set_style_text_color(scr, lv_color_black(), 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_border_width(scr, 0, 0);
    lv_obj_t* lbl = lv_label_create(scr);
    if (lbl) {
        lv_label_set_text(lbl, "页面初始化失败");
        lv_obj_center(lbl);
    }
    s_fallbackScreen = scr;
    lv_screen_load(s_fallbackScreen);
}

void syncMonitorPageVisibility(IPage* page) {
    if (page && page->isMonitoringPage()) app_event_group_set_bits(kSynoPageVisibleBit);
    else                                  app_event_group_clear_bits(kSynoPageVisibleBit);
}

} // namespace

PageManager::PageManager()
    : activeIdx(-1), lastRenderMs(0) {}

void PageManager::registerPage(IPage* page) {
    if (!page) return;
    pages.push_back(page);
    // Screens are created lazily on first entry (or first begin/next switch).
    screens.push_back(nullptr);
}

bool PageManager::ensureScreen(int idx) {
    if (idx < 0 || idx >= (int)pages.size() || idx >= (int)screens.size()) return false;
    if (screens[idx]) return true;

    lv_obj_t* scr = lv_obj_create(nullptr);
    if (!scr) {
        Serial.printf("[PageMgr] Create screen failed idx=%d\n", idx);
        return false;
    }
    lv_obj_set_size(scr, 400, 300);
    lv_obj_set_style_bg_color(scr, lv_color_white(), 0);
    lv_obj_set_style_text_color(scr, lv_color_black(), 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_border_width(scr, 0, 0);

    if (!pages[idx]->setup(scr)) {
        Serial.printf("[PageMgr] Page setup failed idx=%d\n", idx);
        pages[idx]->teardown(scr);
        lv_obj_delete(scr);
        return false;
    }

    screens[idx] = scr;
    Serial.printf("[PageMgr] Created page screen idx=%d\n", idx);
    {
        char stage[48];
        snprintf(stage, sizeof(stage), "page_setup_after idx=%d", idx);
        memBaselineLog(stage);
    }
    return true;
}

void PageManager::begin() {
    activeIdx = -1;
    lastRenderMs = 0;
    int count = (int)pages.size();
    for (int i = 0; i < count; i++) {
        if (ensureScreen(i)) {
            activeIdx = i;
            lv_screen_load(screens[i]);
            break;
        }
    }
    syncMonitorPageVisibility(activeIdx >= 0 ? pages[activeIdx] : nullptr);
    if (activeIdx < 0 && count > 0) {
        Serial.printf("[PageMgr] All %d pages failed to initialize\n", count);
        showFallbackScreen();
    }
    Serial.printf("[PageMgr] Registered %d pages\n", count);
}

void PageManager::update(DataContext& ctx) {
    if (pages.empty() || activeIdx < 0 || activeIdx >= (int)pages.size()) return;
    bool force = (ctx.nas.dirty && pages[activeIdx]->isMonitoringPage());
    if (force) ctx.nas.dirty = false;
    uint32_t now = millis();
    uint32_t interval = pages[activeIdx]->refreshInterval();
    if (force || now - lastRenderMs >= interval) {
        bool after_switch = (lastRenderMs == 0);
        lastRenderMs = now;
        pages[activeIdx]->render(ctx);
        if (after_switch) {
            char stage[48];
            snprintf(stage, sizeof(stage), "page_render_after_switch idx=%d", activeIdx);
            memBaselineLog(stage);
        }
    }
}

void PageManager::nextPage(DataContext& ctx) {
    int count = (int)pages.size();
    if (count == 0) return;

    int nextIdx = -1;
    for (int step = 1; step <= count; step++) {
        int candidate = (activeIdx + step) % count;
        if (candidate < 0) candidate += count;
        if (!ensureScreen(candidate)) continue;
        nextIdx = candidate;
        break;
    }
    if (nextIdx < 0) {
        Serial.printf("[PageMgr] nextPage failed, no page available from idx=%d\n", activeIdx);
        return;
    }

    activeIdx = nextIdx;
    lv_screen_load(screens[activeIdx]);
    lastRenderMs = 0;
    ctx.nas.dirty = true;
    Serial.printf("[PageMgr] nextPage t=%lu -> page %d", millis(), activeIdx);
    bool isMonitor = pages[activeIdx]->isMonitoringPage();
    syncMonitorPageVisibility(pages[activeIdx]);
    Serial.printf("[PageMgr] Switched to page %d monitor=%d\n", activeIdx, isMonitor);
}

IPage* PageManager::currentPage() {
    if (activeIdx >= 0 && activeIdx < (int)pages.size()) return pages[activeIdx];
    return nullptr;
}

int PageManager::currentIndex() { return activeIdx; }
int PageManager::pageCount() { return (int)pages.size(); }
