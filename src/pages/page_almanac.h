#pragma once

#include "../core/ipage.h"
#include <lvgl.h>

class PageAlmanac : public IPage {
public:
    PageAlmanac();
    bool setup(lv_obj_t* screen) override;
    void teardown(lv_obj_t* screen) override;
    void render(const DataContext& ctx) override;
    uint32_t refreshInterval() const override { return 1000; }

private:
    void build_static_ui(lv_obj_t* scr);

    lv_obj_t* screen_;
    lv_obj_t* root_;

    lv_obj_t* lbl_year_month_;
    lv_obj_t* lbl_big_day_;
    lv_obj_t* lbl_lunar_month_;
    lv_obj_t* lbl_weekday_;
    lv_obj_t* lbl_festival_badge_;
    lv_obj_t* lbl_gz_year_;

    lv_obj_t* lbl_r_title_;
    lv_obj_t* lbl_r_ganzhi_;
    lv_obj_t* badge_yi_;
    lv_obj_t* lbl_yi_val_;
    lv_obj_t* badge_ji_;
    lv_obj_t* lbl_ji_val_;
    lv_obj_t* divider_;
    lv_obj_t* lbl_shenwei_a_;
    lv_obj_t* lbl_shenwei_b_;
    lv_obj_t* lbl_chongsha_;
    lv_obj_t* lbl_xingsu_;
    lv_obj_t* lbl_taishen_box_;
    lv_obj_t* lbl_taishen_;

    lv_obj_t* empty_hint_;
    uint32_t last_ver_;
    int last_day_;
    int last_month_key_;
    bool built_;
};