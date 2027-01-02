#include "page_almanac.h"
#include "../hal/top_bar.h"
#include "../core/mem_baseline.h"
#include "../utils/cal_layout.h"
#include "../assets/lv_font_custom.h"
#include <lvgl.h>
#include <cstring>
#include <cstdio>
#include <esp_log.h>

static const char* kTag = "Almanac";
static const char* kWeekdaysZh[] = {"星期日","星期一","星期二","星期三","星期四","星期五","星期六"};

PageAlmanac::PageAlmanac()
    : screen_(nullptr)
    , root_(nullptr)
    , lbl_year_month_(nullptr), lbl_big_day_(nullptr)
    , lbl_lunar_month_(nullptr)
    , lbl_weekday_(nullptr), lbl_festival_badge_(nullptr), lbl_gz_year_(nullptr)
    , lbl_r_title_(nullptr), lbl_r_ganzhi_(nullptr)
    , badge_yi_(nullptr), lbl_yi_val_(nullptr)
    , badge_ji_(nullptr), lbl_ji_val_(nullptr)
    , divider_(nullptr)
    , lbl_shenwei_a_(nullptr), lbl_shenwei_b_(nullptr)
    , lbl_chongsha_(nullptr), lbl_xingsu_(nullptr)
    , lbl_taishen_box_(nullptr), lbl_taishen_(nullptr)
    , empty_hint_(nullptr), last_ver_(0), last_day_(-1), last_month_key_(-1), built_(false) {}

static char* trim(char* s) {
    if (!s) return s;
    while (*s == ' ') memmove(s, s + 1, strlen(s));
    size_t len = strlen(s);
    while (len > 0 && (s[len-1] == ' ' || s[len-1] == '\n' || s[len-1] == '\r')) {
        s[--len] = '\0';
    }
    return s;
}

static lv_obj_t* make_badge(lv_obj_t* parent, const char* txt, bool dark) {
    lv_obj_t* lbl = lv_label_create(parent);
    lv_label_set_text(lbl, txt);
    lv_obj_set_style_pad_hor(lbl, 6, 0);
    lv_obj_set_style_pad_ver(lbl, 2, 0);
    lv_obj_set_style_radius(lbl, 3, 0);
    if (dark) {
        lv_obj_set_style_bg_color(lbl, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(lbl, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
        lv_obj_set_style_text_font(lbl, &zh_font_16, 0);
    } else {
        lv_obj_set_style_bg_color(lbl, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(lbl, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(lbl, lv_color_black(), 0);
        lv_obj_set_style_border_width(lbl, 1, 0);
        lv_obj_set_style_radius(lbl, 4, 0);
        lv_obj_set_style_text_color(lbl, lv_color_black(), 0);
        lv_obj_set_style_text_font(lbl, &zh_font_16, 0);
    }
    return lbl;
}

static void split_shenwei(const char* src,
                          char* out_a, size_t a_max,
                          char* out_b, size_t b_max) {
    out_a[0] = '\0';
    out_b[0] = '\0';
    if (!src || strlen(src) == 0) return;

    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s", src);
    trim(tmp);

    const char* prefixes[] = {"吉神方位", "贵神方位", "吉神", "贵神", nullptr};
    for (int i = 0; prefixes[i]; i++) {
        size_t plen = strlen(prefixes[i]);
        if (strncmp(tmp, prefixes[i], plen) == 0) {
            char* rest = tmp + plen;
            while (*rest == ' ') rest++;
            memmove(tmp, rest, strlen(rest) + 1);
            break;
        }
    }

    const char* yg = strstr(tmp, "阳贵");
    if (yg) {
        size_t pre_len = yg - tmp;
        while (pre_len > 0 && (tmp[pre_len-1] == ' ' || tmp[pre_len-1] == '.')) pre_len--;
        snprintf(out_a, a_max, "%.*s", (int)pre_len, tmp);
        snprintf(out_b, b_max, "%s", yg);
    } else {
        snprintf(out_a, a_max, "%s", tmp);
    }
}

static void wrap_taishen(const char* src, char* out, size_t maxlen) {
    if (!src || strlen(src) == 0) { out[0] = '\0'; return; }
    const char* last_comma = strrchr(src, ',');
    const char* last_dunhao = strrchr(src, '\xe3');
    const char* last_sep = nullptr;
    if (last_comma && last_dunhao) last_sep = (last_comma > last_dunhao) ? last_comma : last_dunhao;
    else if (last_comma) last_sep = last_comma;
    else last_sep = last_dunhao;
    if (last_sep) {
        size_t first_len = (last_sep - src) + 1;
        snprintf(out, maxlen, "今日胎神 %.*s\n%s", (int)first_len, src, last_sep + 1);
    } else {
        snprintf(out, maxlen, "今日胎神 %s", src);
    }
}

bool PageAlmanac::setup(lv_obj_t* screen) {
    if (!screen) return false;
    if (built_) return screen_ == screen;
    screen_ = screen;
    if (!TopBar::create(screen, TopBar::kWeather)) return false;
    build_static_ui(screen);
    if (!root_) return false;
    built_ = true;
    return true;
}

void PageAlmanac::teardown(lv_obj_t* screen) {
    if (!screen || screen != screen_) return;
    TopBar::destroy(screen);
    screen_ = nullptr;
    root_ = nullptr;
    lbl_year_month_ = nullptr;
    lbl_big_day_ = nullptr;
    lbl_lunar_month_ = nullptr;
    lbl_weekday_ = nullptr;
    lbl_festival_badge_ = nullptr;
    lbl_gz_year_ = nullptr;
    lbl_r_title_ = nullptr;
    lbl_r_ganzhi_ = nullptr;
    badge_yi_ = nullptr;
    lbl_yi_val_ = nullptr;
    badge_ji_ = nullptr;
    lbl_ji_val_ = nullptr;
    divider_ = nullptr;
    lbl_shenwei_a_ = nullptr;
    lbl_shenwei_b_ = nullptr;
    lbl_chongsha_ = nullptr;
    lbl_xingsu_ = nullptr;
    lbl_taishen_box_ = nullptr;
    lbl_taishen_ = nullptr;
    empty_hint_ = nullptr;
    last_ver_ = 0;
    last_day_ = -1;
    last_month_key_ = -1;
    built_ = false;
}

void PageAlmanac::build_static_ui(lv_obj_t* scr) {
    root_ = lv_obj_create(scr);
    if (!root_) return;
    lv_obj_set_size(root_, 400, 251);
    lv_obj_set_pos(root_, 0, 36);
    lv_obj_set_style_pad_all(root_, 0, 0);
    lv_obj_set_style_bg_color(root_, lv_color_white(), 0);
    lv_obj_set_style_border_width(root_, 0, 0);
    lv_obj_set_style_radius(root_, 0, 0);
    lv_obj_clear_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(root_, LV_OBJ_FLAG_LAYOUT_1);

    // ================== LEFT COLUMN ==================
    // 上留白 24px (root_内 y=24 起)

    lbl_year_month_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lbl_year_month_, &zh_font_16, 0);
    lv_obj_set_style_text_color(lbl_year_month_, lv_color_black(), 0);
    lv_obj_set_style_text_align(lbl_year_month_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lbl_year_month_, 6, 0);
    lv_obj_set_width(lbl_year_month_, 132);

    lbl_big_day_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lbl_big_day_, &digit_92, 0);
    lv_obj_set_style_text_color(lbl_big_day_, lv_color_black(), 0);
    lv_obj_set_style_text_align(lbl_big_day_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lbl_big_day_, 0, 37);
    lv_obj_set_width(lbl_big_day_, 144);

    lbl_lunar_month_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lbl_lunar_month_, &zh_lunar_24, 0);
    lv_obj_set_style_text_color(lbl_lunar_month_, lv_color_black(), 0);
    lv_obj_set_style_text_align(lbl_lunar_month_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lbl_lunar_month_, 6, 122);
    lv_obj_set_width(lbl_lunar_month_, 132);

    lbl_weekday_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lbl_weekday_, &zh_font_16, 0);
    lv_obj_set_style_text_color(lbl_weekday_, lv_color_black(), 0);
    lv_obj_set_style_text_align(lbl_weekday_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lbl_weekday_, 6, 150);
    lv_obj_set_width(lbl_weekday_, 132);

    lbl_festival_badge_ = make_badge(root_, "", true);
    lv_obj_add_flag(lbl_festival_badge_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_text_align(lbl_festival_badge_, LV_TEXT_ALIGN_CENTER, 0);

    lbl_gz_year_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lbl_gz_year_, &zh_font_16, 0);
    lv_obj_set_style_text_color(lbl_gz_year_, lv_color_black(), 0);
    lv_obj_set_style_text_align(lbl_gz_year_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lbl_gz_year_, 6, 204);
    lv_obj_set_width(lbl_gz_year_, 132);

    // ================== RIGHT COLUMN ==================
    // x=146~396, avail=250

    lbl_r_title_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lbl_r_title_, &zh_lunar_24, 0);
    lv_obj_set_style_text_color(lbl_r_title_, lv_color_black(), 0);
    lv_obj_set_pos(lbl_r_title_, 146, -2);
    lv_obj_set_width(lbl_r_title_, 250);

    lbl_r_ganzhi_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lbl_r_ganzhi_, &zh_font_16, 0);
    lv_obj_set_style_text_color(lbl_r_ganzhi_, lv_color_black(), 0);
    lv_obj_set_pos(lbl_r_ganzhi_, 146, 30);
    lv_obj_set_width(lbl_r_ganzhi_, 250);

    badge_yi_ = make_badge(root_, "宜", true);
    lv_obj_set_pos(badge_yi_, 146, 50);

    lbl_yi_val_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lbl_yi_val_, &zh_font_16, 0);
    lv_obj_set_style_text_color(lbl_yi_val_, lv_color_black(), 0);
    lv_obj_set_pos(lbl_yi_val_, 182, 52);
    lv_obj_set_width(lbl_yi_val_, 214);
    lv_label_set_long_mode(lbl_yi_val_, LV_LABEL_LONG_WRAP);

    badge_ji_ = make_badge(root_, "忌", true);
    lv_obj_set_pos(badge_ji_, 146, 80);

    lbl_ji_val_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lbl_ji_val_, &zh_font_16, 0);
    lv_obj_set_style_text_color(lbl_ji_val_, lv_color_black(), 0);
    lv_obj_set_pos(lbl_ji_val_, 182, 82);
    lv_obj_set_width(lbl_ji_val_, 214);
    lv_label_set_long_mode(lbl_ji_val_, LV_LABEL_LONG_WRAP);

    divider_ = lv_obj_create(root_);
    lv_obj_set_pos(divider_, 146, 112);
    lv_obj_set_size(divider_, 250, 1);
    lv_obj_set_style_bg_color(divider_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(divider_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(divider_, 0, 0);
    lv_obj_clear_flag(divider_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(divider_, LV_OBJ_FLAG_LAYOUT_1);

    lbl_shenwei_a_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lbl_shenwei_a_, &zh_font_16, 0);
    lv_obj_set_style_text_color(lbl_shenwei_a_, lv_color_black(), 0);
    lv_obj_set_pos(lbl_shenwei_a_, 146, 120);
    lv_obj_set_width(lbl_shenwei_a_, 250);

    lbl_shenwei_b_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lbl_shenwei_b_, &zh_font_16, 0);
    lv_obj_set_style_text_color(lbl_shenwei_b_, lv_color_black(), 0);
    lv_obj_set_pos(lbl_shenwei_b_, 146, 140);
    lv_obj_set_width(lbl_shenwei_b_, 250);

    lbl_chongsha_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lbl_chongsha_, &zh_font_16, 0);
    lv_obj_set_style_text_color(lbl_chongsha_, lv_color_black(), 0);
    lv_obj_set_pos(lbl_chongsha_, 146, 160);
    lv_obj_set_width(lbl_chongsha_, 250);

    lbl_xingsu_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lbl_xingsu_, &zh_font_16, 0);
    lv_obj_set_style_text_color(lbl_xingsu_, lv_color_black(), 0);
    lv_obj_set_pos(lbl_xingsu_, 146, 180);
    lv_obj_set_width(lbl_xingsu_, 250);

    lbl_taishen_box_ = lv_obj_create(root_);
    lv_obj_set_pos(lbl_taishen_box_, 146, 200);
    lv_obj_set_size(lbl_taishen_box_, 250, 48);
    lv_obj_set_style_border_color(lbl_taishen_box_, lv_color_black(), 0);
    lv_obj_set_style_border_width(lbl_taishen_box_, 1, 0);
    lv_obj_set_style_radius(lbl_taishen_box_, 4, 0);
    lv_obj_set_style_pad_all(lbl_taishen_box_, 0, 0);
    lv_obj_set_style_bg_color(lbl_taishen_box_, lv_color_white(), 0);
    lv_obj_clear_flag(lbl_taishen_box_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(lbl_taishen_box_, LV_OBJ_FLAG_LAYOUT_1);
    lv_obj_add_flag(lbl_taishen_box_, LV_OBJ_FLAG_HIDDEN);

    lbl_taishen_ = lv_label_create(lbl_taishen_box_);
    lv_obj_set_style_text_font(lbl_taishen_, &zh_font_16, 0);
    lv_obj_set_style_text_color(lbl_taishen_, lv_color_black(), 0);
    lv_label_set_long_mode(lbl_taishen_, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_taishen_, 242);
    lv_obj_set_pos(lbl_taishen_, 4, 8);

    empty_hint_ = lv_label_create(root_);
    lv_obj_set_style_text_font(empty_hint_, &zh_font_16, 0);
    lv_obj_set_style_text_color(empty_hint_, lv_color_black(), 0);
    lv_obj_set_pos(empty_hint_, 0, 120);
    lv_obj_set_width(empty_hint_, 400);
    lv_obj_set_style_text_align(empty_hint_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(empty_hint_, "老黄历数据加载中...");
    lv_obj_add_flag(empty_hint_, LV_OBJ_FLAG_HIDDEN);
}

void PageAlmanac::render(const DataContext& ctx) {
    if (!built_ || !root_) return;
    TopBar::update(ctx);

    int mk = cal_month_key(ctx.local);
    bool date_changed = (mk != last_month_key_ || ctx.local.tm_mday != last_day_);
    bool alm_changed = (ctx.almanacVersion != last_ver_);
    if (!date_changed && !alm_changed) return;
    last_month_key_ = mk;
    last_day_ = ctx.local.tm_mday;
    last_ver_ = ctx.almanacVersion;

    ESP_LOGI(kTag, "=== Almanac render ===");
    ESP_LOGI(kTag, "valid=%d ver=%lu", ctx.almanacValid, ctx.almanacVersion);

    char buf[256];

    // LEFT COLUMN
    snprintf(buf, sizeof(buf), "%d年", ctx.local.tm_year + 1900);
    lv_label_set_text(lbl_year_month_, buf);

    snprintf(buf, sizeof(buf), "%d", ctx.local.tm_mday);
    lv_label_set_text(lbl_big_day_, buf);

    static const char* kMonthZh[] = {
        "一月","二月","三月","四月","五月","六月",
        "七月","八月","九月","十月","十一月","十二月"
    };
    int m = ctx.local.tm_mon;
    snprintf(buf, sizeof(buf), "%s", (m >= 0 && m < 12) ? kMonthZh[m] : "");
    lv_label_set_text(lbl_lunar_month_, buf);
    lv_label_set_text(lbl_weekday_, kWeekdaysZh[ctx.local.tm_wday]);

    char lm[32], ld[32];
    snprintf(lm, sizeof(lm), "%s", ctx.almanacLunarMonth); trim(lm);
    snprintf(ld, sizeof(ld), "%s", ctx.almanacLunarDay); trim(ld);

    const char* fest = nullptr;
    if (strlen(ctx.almanacLunarFestival) > 0) fest = ctx.almanacLunarFestival;
    else if (strlen(ctx.almanacJieqi) > 0) fest = ctx.almanacJieqi;
    else if (strlen(ctx.almanacFestival) > 0) fest = ctx.almanacFestival;

    char fest_buf[32];
    if (fest) {
        snprintf(fest_buf, sizeof(fest_buf), "%s", fest);
        const char* suffixes[] = {"纪念日", "诞辰", "忌日", nullptr};
        for (int si = 0; suffixes[si]; si++) {
            size_t slen = strlen(suffixes[si]);
            size_t flen = strlen(fest_buf);
            if (flen > slen && memcmp(fest_buf + flen - slen, suffixes[si], slen) == 0) {
                fest_buf[flen - slen] = ' ';
                break;
            }
        }
        fest = fest_buf;
    }

    if (fest) {
        lv_label_set_text(lbl_festival_badge_, fest);
        lv_obj_clear_flag(lbl_festival_badge_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_width(lbl_festival_badge_, LV_SIZE_CONTENT);
        lv_obj_refr_size(lbl_festival_badge_);
        lv_coord_t bw = lv_obj_get_width(lbl_festival_badge_);
        lv_obj_set_pos(lbl_festival_badge_, 72 - bw / 2, 170);
    } else {
        lv_obj_add_flag(lbl_festival_badge_, LV_OBJ_FLAG_HIDDEN);
    }

    if (strlen(ctx.almanacGanzhiYear) > 0 && strlen(ctx.almanacShengxiao) > 0) {
        snprintf(buf, sizeof(buf), "%s年 %s", ctx.almanacGanzhiYear, ctx.almanacShengxiao);
        lv_label_set_text(lbl_gz_year_, buf);
    } else {
        lv_label_set_text(lbl_gz_year_, "");
    }

    if (ctx.almanacValid && strlen(ctx.almanacYi) > 0) {
        lv_obj_add_flag(empty_hint_, LV_OBJ_FLAG_HIDDEN);

        // RIGHT - 农历标题 "农历 十一月初九  仲冬" (不用中点，避免方框)
        if (strlen(ctx.almanacLunarMonth) > 0 && strlen(ctx.almanacLunarDay) > 0) {
            char lalt[32];
            snprintf(lalt, sizeof(lalt), "%s", ctx.almanacLunarMonthAlt); trim(lalt);
            if (strlen(lalt) > 0) {
                snprintf(buf, sizeof(buf), "农历 %s%s %s", lm, ld, lalt);
            } else {
                snprintf(buf, sizeof(buf), "农历 %s%s", lm, ld);
            }
            lv_label_set_text(lbl_r_title_, buf);
        } else {
            lv_label_set_text(lbl_r_title_, "");
        }

        // RIGHT - 日干支纳音
        if (strlen(ctx.almanacGanzhiDay) > 0) {
            char wnx[32];
            snprintf(wnx, sizeof(wnx), "%s", ctx.almanacWuxingNaDay); trim(wnx);
            if (strlen(wnx) > 0) {
                snprintf(buf, sizeof(buf), "%s日 纳音: %s",
                    ctx.almanacGanzhiDay, wnx);
            } else {
                snprintf(buf, sizeof(buf), "%s日", ctx.almanacGanzhiDay);
            }
            lv_label_set_text(lbl_r_ganzhi_, buf);
        } else {
            lv_label_set_text(lbl_r_ganzhi_, "");
        }

        // RIGHT - 宜
        if (strlen(ctx.almanacYi) > 0) {
            char yi_trimmed[128];
            snprintf(yi_trimmed, sizeof(yi_trimmed), "%s", ctx.almanacYi);
            trim(yi_trimmed);
            char replaced[160];
            snprintf(replaced, sizeof(replaced), "%s", yi_trimmed);
            for (char* p = replaced; *p; p++) {
                if (*p == '.') { *p = ' '; }
            }
            lv_label_set_text(lbl_yi_val_, replaced);
            lv_obj_clear_flag(badge_yi_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(lbl_yi_val_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(badge_yi_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(lbl_yi_val_, LV_OBJ_FLAG_HIDDEN);
        }

        // RIGHT - 忌
        if (strlen(ctx.almanacJi) > 0) {
            char ji_trimmed[128];
            snprintf(ji_trimmed, sizeof(ji_trimmed), "%s", ctx.almanacJi);
            trim(ji_trimmed);
            char replaced[160];
            snprintf(replaced, sizeof(replaced), "%s", ji_trimmed);
            for (char* p = replaced; *p; p++) {
                if (*p == '.') { *p = ' '; }
            }
            lv_label_set_text(lbl_ji_val_, replaced);
            lv_obj_clear_flag(badge_ji_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(lbl_ji_val_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(badge_ji_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(lbl_ji_val_, LV_OBJ_FLAG_HIDDEN);
        }

        lv_obj_clear_flag(divider_, LV_OBJ_FLAG_HIDDEN);

        // RIGHT - shenwei split 2 lines, no prefix
        char swa[128], swb[128];
        split_shenwei(ctx.almanacShenwei, swa, sizeof(swa), swb, sizeof(swb));
        lv_label_set_text(lbl_shenwei_a_, swa);
        if (strlen(swb) > 0) {
            lv_label_set_text(lbl_shenwei_b_, swb);
            lv_obj_clear_flag(lbl_shenwei_b_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_label_set_text(lbl_shenwei_b_, "");
            lv_obj_add_flag(lbl_shenwei_b_, LV_OBJ_FLAG_HIDDEN);
        }

        // RIGHT - 冲煞 + 岁煞
        char ctrim[32], strim[24];
        snprintf(ctrim, sizeof(ctrim), "%s", ctx.almanacChong); trim(ctrim);
        snprintf(strim, sizeof(strim), "%s", ctx.almanacSha); trim(strim);
        if (strlen(ctrim) > 0 || strlen(strim) > 0) {
            if (strlen(ctrim) > 0 && strlen(strim) > 0) {
                snprintf(buf, sizeof(buf), "冲煞 %s  %s", ctrim, strim);
            } else if (strlen(ctrim) > 0) {
                snprintf(buf, sizeof(buf), "冲煞 %s", ctrim);
            } else {
                snprintf(buf, sizeof(buf), "%s", strim);
            }
            lv_label_set_text(lbl_chongsha_, buf);
        } else {
            lv_label_set_text(lbl_chongsha_, "");
        }

        // RIGHT - 星宿
        char xtrim[32];
        snprintf(xtrim, sizeof(xtrim), "%s", ctx.almanacXingsu); trim(xtrim);
        if (strlen(xtrim) > 0) {
            snprintf(buf, sizeof(buf), "星宿 %s", xtrim);
            lv_label_set_text(lbl_xingsu_, buf);
        } else {
            lv_label_set_text(lbl_xingsu_, "");
        }

        // RIGHT - 胎神 box
        char ttrim[160];
        snprintf(ttrim, sizeof(ttrim), "%s", ctx.almanacTaishen); trim(ttrim);
        if (strlen(ttrim) > 0) {
            char wrapped[200];
            wrap_taishen(ttrim, wrapped, sizeof(wrapped));
            lv_label_set_text(lbl_taishen_, wrapped);
            lv_obj_clear_flag(lbl_taishen_box_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(lbl_taishen_box_, LV_OBJ_FLAG_HIDDEN);
        }

    } else {
        lv_obj_add_flag(badge_yi_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_yi_val_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(badge_ji_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_ji_val_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(divider_, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(lbl_r_title_, "");
        lv_label_set_text(lbl_r_ganzhi_, "");
        lv_label_set_text(lbl_shenwei_a_, "");
        lv_obj_add_flag(lbl_shenwei_b_, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(lbl_chongsha_, "");
        lv_label_set_text(lbl_xingsu_, "");
        lv_obj_add_flag(lbl_taishen_box_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(empty_hint_, LV_OBJ_FLAG_HIDDEN);
    }
}