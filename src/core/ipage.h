#pragma once

#include "data_context.h"
#include <lvgl.h>

class IPage {
public:
    virtual ~IPage() = default;

    // Called by PageManager when this page's screen is first created.
    // The page must build its UI as a child of `screen` and return false if
    // initialization fails. On false, PageManager calls teardown(screen) once
    // and then deletes the screen; setup() must not delete the screen.
    virtual bool setup(lv_obj_t* screen) {
        (void)screen;
        return true;
    }

    // Release resources owned by the page. Page-owned LVGL canvas objects must
    // be deleted before their pixel buffers are freed. Do not delete `screen`:
    // PageManager owns it and deletes it after teardown returns. Must be safe
    // to call repeatedly and must validate screen ownership.
    virtual void teardown(lv_obj_t* screen) {
        (void)screen;
    }

    virtual void render(const DataContext& ctx) = 0;
    virtual uint32_t refreshInterval() const = 0;
    virtual bool needsDataRefresh() const { return false; }
    virtual bool isMonitoringPage() const { return false; }
};
