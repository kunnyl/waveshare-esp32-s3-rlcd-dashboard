#pragma once

#include <Arduino.h>
#include "lvgl.h"

class BootScreen {
public:
    static void show(const char* status = "启动中...",
                     const char* detail = "准备系统");
    static void updateStatus(const char* status);
    static void updateDetail(const char* detail);
    static void finish();

private:
    static lv_obj_t* s_screen;
    static lv_obj_t* s_prevScreen;
    static lv_obj_t* s_lbl_status;
    static lv_obj_t* s_lbl_detail;
};
