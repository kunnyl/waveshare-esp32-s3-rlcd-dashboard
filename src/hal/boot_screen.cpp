#include "boot_screen.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

extern lv_font_t zh_font_16;

lv_obj_t* BootScreen::s_lbl_status = nullptr;
lv_obj_t* BootScreen::s_lbl_detail = nullptr;

void BootScreen::show(const char* status, const char* detail) {
    lv_obj_t* screen = lv_scr_act();
    lv_obj_clean(screen);
    lv_obj_set_style_bg_color(screen, lv_color_white(), 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* title = lv_label_create(screen);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(title, lv_color_black(), 0);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(title, "Dashboard");
    lv_obj_align(title, LV_ALIGN_CENTER, 0, -50);

    s_lbl_status = lv_label_create(screen);
    lv_obj_set_style_text_font(s_lbl_status, &zh_font_16, 0);
    lv_obj_set_style_text_color(s_lbl_status, lv_color_black(), 0);
    lv_obj_set_style_text_align(s_lbl_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_lbl_status, status ? status : "启动中...");
    lv_obj_align(s_lbl_status, LV_ALIGN_CENTER, 0, 10);

    s_lbl_detail = lv_label_create(screen);
    lv_obj_set_style_text_font(s_lbl_detail, &zh_font_16, 0);
    lv_obj_set_style_text_color(s_lbl_detail, lv_color_black(), 0);
    lv_obj_set_style_text_align(s_lbl_detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_lbl_detail, detail ? detail : "");
    lv_label_set_long_mode(s_lbl_detail, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(s_lbl_detail, 360);
    lv_obj_align(s_lbl_detail, LV_ALIGN_CENTER, 0, 50);

    lv_refr_now(nullptr);
}

void BootScreen::updateStatus(const char* status) {
    if (s_lbl_status && status) {
        lv_label_set_text(s_lbl_status, status);
        lv_refr_now(nullptr);
    }
}

void BootScreen::updateDetail(const char* detail) {
    if (s_lbl_detail && detail) {
        lv_label_set_text(s_lbl_detail, detail);
        lv_refr_now(nullptr);
    }
}

void BootScreen::finish() {
    lv_obj_clean(lv_scr_act());
    s_lbl_status = nullptr;
    s_lbl_detail = nullptr;
    lv_refr_now(nullptr);
}