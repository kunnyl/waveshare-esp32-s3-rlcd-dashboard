#pragma once

#include <Arduino.h>
#include "lvgl.h"
#include "display_bsp.h"
#include "lvgl_bsp.h"

class Display {
public:
    static constexpr int WIDTH = 400;
    static constexpr int HEIGHT = 300;

    Display();
    bool begin();
    void loop();
    bool isReady() const { return ready_; }

    lv_display_t* getLVGLDisplay() { return disp; }
    DisplayPort*  getRLCD()       { return rlcd; }

private:
    DisplayPort*  rlcd;
    lv_display_t* disp;
    bool          ready_;

    static void lvglFlushCallback(lv_display_t* d, const lv_area_t* area, uint8_t* color_p);
};