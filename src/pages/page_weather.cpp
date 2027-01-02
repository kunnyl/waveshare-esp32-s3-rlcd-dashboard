#include "page_weather.h"
#include "../hal/ui_celsius_marker.h"
#include "../hal/top_bar.h"
#include "../core/mem_baseline.h"
#include <include/lvgl/lvgl.h>
#include <include/lvgl/widgets/lv_label.h>
#include <include/lvgl/core/lv_obj.h>
#include <Arduino.h>
#include <time.h>
#include <string.h>

extern lv_font_t zh_font_16;
extern lv_font_t qweather_icons_36;

static const char* kWeekCn[] = {"周日", "周一", "周二", "周三", "周四", "周五", "周六"};

// ============ icon codepoint mapping ============
static uint32_t weather_icon_codepoint(const char* code) {
    if (!code || code[0] == '\0') return 0xF146;
    int icon = atoi(code);
    if (icon >= 100 && icon <= 104) return 0xF101 + (icon - 100);
    if (icon >= 150 && icon <= 153) return 0xF106 + (icon - 150);
    if (icon >= 300 && icon <= 318) return 0xF10A + (icon - 300);
    if (icon >= 350 && icon <= 351) return 0xF11D + (icon - 350);
    if (icon == 399) return 0xF11F;
    if (icon >= 400 && icon <= 410) return 0xF120 + (icon - 400);
    if (icon >= 456 && icon <= 457) return 0xF12B + (icon - 456);
    if (icon == 499) return 0xF12D;
    if (icon >= 500 && icon <= 504) return 0xF12E + (icon - 500);
    if (icon >= 507 && icon <= 515) return 0xF133 + (icon - 507);
    if (icon >= 800 && icon <= 807) return 0xF13C + (icon - 800);
    if (icon == 900) return 0xF144;
    if (icon == 901) return 0xF145;
    if (icon == 9999) return 0xF1CB;
    return 0xF146;
}

static void encode_icon_utf8(char out[5], uint32_t cp) {
    if (cp <= 0x7F) { out[0] = (char)cp; out[1] = 0; return; }
    if (cp <= 0x7FF) { out[0] = (char)(0xC0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 0x3F)); out[2] = 0; return; }
    if (cp <= 0xFFFF) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        out[3] = 0; return;
    }
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    out[4] = 0;
}

// ============ weekday from YYYY-MM-DD ============
static const char* weekday_from_date(const char* date) {
    int y = 0, m = 0, d = 0;
    if (!date || sscanf(date, "%d-%d-%d", &y, &m, &d) != 3) return "--";
    struct tm t = {};
    t.tm_year = y - 1900;
    t.tm_mon = m - 1;
    t.tm_mday = d;
    time_t ep = mktime(&t);
    if (ep <= 0) return "--";
    localtime_r(&ep, &t);
    if (t.tm_wday < 0 || t.tm_wday > 6) return "--";
    return kWeekCn[t.tm_wday];
}

// ============ strip "污染" suffix from AQI category ============
static void strip_pollution_suffix(char* out, size_t out_len, const char* cat) {
    if (!cat || !cat[0]) { snprintf(out, out_len, "--"); return; }
    size_t len = strlen(cat);
    if (len >= 4 && strcmp(cat + len - 4, "污染") == 0) {
        snprintf(out, out_len, "%.*s", (int)(len - 4), cat);
    } else {
        snprintf(out, out_len, "%s", cat);
    }
}

// ============ Sun countdown ============
static time_t time_on_day(const struct tm& local, const char* hhmm, int day_offset) {
    int h = 0, m = 0;
    if (!hhmm || sscanf(hhmm, "%d:%d", &h, &m) != 2) return (time_t)-1;
    if (h < 0 || h >= 24 || m < 0 || m >= 60) return (time_t)-1;
    struct tm t = local;
    t.tm_sec = 0;
    t.tm_min = m;
    t.tm_hour = h;
    t.tm_mday += day_offset;
    t.tm_isdst = -1;
    return mktime(&t);
}

static void format_sun_countdown(const struct tm& local,
                                 const char* sunrise_today,
                                 const char* sunset_today,
                                 const char* sunrise_tomorrow,
                                 char* out, size_t out_len) {
    out[0] = '\0';
    if (!sunrise_today[0] || !sunset_today[0]) {
        snprintf(out, out_len, "距日落 --:--");
        return;
    }
    time_t now = mktime((struct tm*)&local);
    time_t sr = time_on_day(local, sunrise_today, 0);
    time_t ss = time_on_day(local, sunset_today, 0);
    if (now <= 0 || sr <= 0 || ss <= 0) {
        snprintf(out, out_len, "距日落 --:--");
        return;
    }
    const char* target_name = "日落";
    time_t target = ss;
    if (now < sr) {
        target_name = "日出";
        target = sr;
    } else if (now >= ss) {
        target_name = "日出";
        const char* tm_sr = (sunrise_tomorrow && sunrise_tomorrow[0]) ? sunrise_tomorrow : sunrise_today;
        target = time_on_day(local, tm_sr, 1);
    }
    if (target <= now) {
        snprintf(out, out_len, "距日落 --:--");
        return;
    }
    int total_min = (int)((target - now + 59) / 60);
    int hours = total_min / 60;
    int mins = total_min % 60;
    snprintf(out, out_len, "距%s %02d:%02d", target_name, hours, mins);
}

// ============ Advice rules (from reference weather_advice_for_day) ============
static int wind_scale_max(const char* text) {
    if (!text || !text[0]) return 0;
    int max_s = 0, cur = 0;
    bool in_num = false;
    for (const char* p = text; *p; ++p) {
        if (*p >= '0' && *p <= '9') {
            cur = in_num ? cur * 10 + (*p - '0') : (*p - '0');
            in_num = true;
        } else {
            if (in_num && cur > max_s) max_s = cur;
            in_num = false; cur = 0;
        }
    }
    if (in_num && cur > max_s) max_s = cur;
    return max_s;
}

static bool has_keyword(const char* text, const char* kw) {
    return text && kw && strstr(text, kw);
}

static unsigned hash_index(const char* date, unsigned n) {
    if (n <= 1) return 0;
    unsigned h = 0;
    if (date) for (const char* p = date; *p; ++p) h = h * 33u + (unsigned char)(*p);
    return h % n;
}

static const char* pick3(const char* const a[3], const char* date) { return a[hash_index(date, 3)]; }
static const char* pick2(const char* const a[2], const char* date) { return a[hash_index(date, 2)]; }

static const char* advice_for_day(const DataContext::ForecastDay& day, int humidity) {
    const char* text = day.desc;
    const char* date = day.date;
    int tmax = (int)day.tempMax;
    int tmin = (int)day.tempMin;
    int scale_max = wind_scale_max(day.windScale);
    bool has_hum = humidity > 0;

    static const char* kThunder[3] = {"今日有雷阵雨，出门请带伞。","可能有雷电，减少户外逗留。","有雷雨冰雹，注意躲避。"};
    static const char* kHeavyRain[2] = {"今日雨势较大，出行请带伞。","降雨偏强，注意路面湿滑。"};
    static const char* kSnow[3] = {"今日有降雪，注意保暖防滑。","路面可能积雪，出行慢行。","雪天路滑，请注意安全。"};
    static const char* kLightRain[2] = {"今日有小雨，出门建议带伞。","可能有阵雨，记得随身带伞。"};
    static const char* kFog[2] = {"今日有雾，出行注意能见度。","雾气较重，驾车请减速。"};
    static const char* kStrongWind[2] = {"今日风力较大，注意高空坠物。","风力偏强，出门系好衣帽。"};
    static const char* kHot[3] = {"天气较热，注意防晒补水。","气温偏高，避免长时间暴晒。","天气炎热，注意防暑降温。"};
    static const char* kCold[2] = {"气温偏低，注意保暖。","天气较冷，出门请添衣。"};
    static const char* kLargeGap[3] = {"早晚温差大，建议备外套。","温差较大，出门请增减衣物。","早晚较凉，建议随身带件外套。"};
    static const char* kCalm[3] = {"天气平稳，适合轻装出行。","天气不错，适合外出走走。","天气较为舒适，适宜出行。"};

    if (has_keyword(text, "雷") || has_keyword(text, "雹")) return pick3(kThunder, date);
    if (has_keyword(text, "大雨") || has_keyword(text, "暴雨")) return pick2(kHeavyRain, date);
    if (has_keyword(text, "冻雨")) return "今日有冻雨，小心路面结冰。";
    if (has_keyword(text, "雪")) return pick3(kSnow, date);
    if (has_keyword(text, "雨")) return pick2(kLightRain, date);
    if (has_keyword(text, "雾")) return pick2(kFog, date);
    if (has_keyword(text, "霾")) return "空气有霾，减少户外停留。";
    if (has_keyword(text, "沙") || has_keyword(text, "尘")) return "今日有沙尘，减少户外活动。";
    if (scale_max >= 6) return pick2(kStrongWind, date);
    if (tmax >= 30 && has_hum && humidity >= 70) return "天气闷热，注意防暑补水。";
    if (tmax >= 30) return pick3(kHot, date);
    if (tmin <= 0) return "气温接近冰点，注意防寒防滑。";
    if (tmin <= 8) return pick2(kCold, date);
    if (has_hum && humidity <= 30) return "空气干燥，注意补水润唇。";
    if (has_hum && humidity >= 85) return "空气潮湿，衣物注意防潮。";
    if (tmax - tmin >= 10) return pick3(kLargeGap, date);
    return pick3(kCalm, date);
}

// ============ Layout ============
// Screen: 400x300, topbar bottom at Y=22, detail separator at Y=196
// Forecast area spans Y=22 to Y=196 (174px usable)
namespace {

// --- Forecast card columns ---
constexpr int CARD_X[6] = {138, 180, 222, 264, 306, 348};
constexpr int CARD_W     = 34;
constexpr int FORECAST_TOP_Y   = 22;   // topbar separator line
constexpr int FORECAST_BOTTOM_Y = 196;  // detail separator line
constexpr int FORECAST_PAD     = 8;    // breathing room above/below content

// --- Current conditions (Y positions computed at render time) ---
constexpr int CURR_CITY_X   = 20;
constexpr int CURR_TEMP_X   = 20;
constexpr int CURR_ICON_X   = 20;
constexpr int CURR_TEXT_X   = 62;
constexpr int TODAY_RANGE_X = 20;

// --- Detail area ---
constexpr int DETAIL_LINE_X = 20;
constexpr int DETAIL_LINE_Y = 196;
constexpr int DETAIL_LINE_W = 360;
constexpr int DETAIL_TOP_Y    = 202;
constexpr int DETAIL_BOTTOM_Y = 224;
constexpr int COL1_X = 20;
constexpr int COL2_X = 148;
constexpr int COL3_X = 277;
constexpr int ALERT_Y   = 246;
constexpr int ADVICE_Y  = 272;

} // namespace

static lv_obj_t* s_screen = nullptr;

// Current
static lv_obj_t* s_lbl_city = nullptr;
static lv_obj_t* s_lbl_temp = nullptr;
static lv_obj_t* s_lbl_unit = nullptr;
static lv_obj_t* s_lbl_curr_icon = nullptr;
static lv_obj_t* s_lbl_curr_text = nullptr;
static lv_obj_t* s_lbl_today_range = nullptr;

// Forecast cards
struct CardUi {
    lv_obj_t* date = nullptr;
    lv_obj_t* icon = nullptr;
    lv_obj_t* text = nullptr;
    lv_obj_t* range = nullptr;
};
static CardUi s_cards[6];

// Detail (8 labels!)
static lv_obj_t* s_lbl_air = nullptr;
static lv_obj_t* s_lbl_humidity = nullptr;
static lv_obj_t* s_lbl_wind = nullptr;
static lv_obj_t* s_lbl_sunrise = nullptr;
static lv_obj_t* s_lbl_sunset = nullptr;
static lv_obj_t* s_lbl_sun_countdown = nullptr;
static lv_obj_t* s_lbl_alert = nullptr;
static lv_obj_t* s_lbl_advice = nullptr;

bool PageWeather::setup(lv_obj_t* screen) {
    if (!screen) return false;
    if (s_screen) return s_screen == screen;
    s_screen = screen;

    if (!TopBar::create(s_screen, TopBar::kWeather)) {
        return false;
    }

    auto make_label = [&](lv_obj_t* parent, const lv_font_t* font,
                          int x, int y, int w, const char* text,
                          lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
        lv_obj_t* lbl = lv_label_create(parent);
        lv_obj_set_style_text_font(lbl, font, 0);
        lv_label_set_text(lbl, text ? text : "");
        lv_obj_set_style_border_width(lbl, 0, 0);
        lv_obj_set_style_pad_all(lbl, 0, 0);
        lv_obj_set_pos(lbl, x, y);
        if (w > 0) lv_obj_set_width(lbl, w);
        lv_obj_set_style_text_align(lbl, align, 0);
        return lbl;
    };

    // === Current conditions ===
    // Initial Y is a placeholder; real positions computed in render()
    s_lbl_city = make_label(s_screen, &zh_font_16, CURR_CITY_X, FORECAST_TOP_Y, 135, "--");

    s_lbl_temp = lv_label_create(s_screen);
    lv_obj_set_style_text_font(s_lbl_temp, &lv_font_montserrat_48, 0);
    lv_label_set_text(s_lbl_temp, "--");
    lv_obj_set_style_border_width(s_lbl_temp, 0, 0);
    lv_obj_set_style_pad_all(s_lbl_temp, 0, 0);
    lv_obj_set_pos(s_lbl_temp, CURR_TEMP_X, FORECAST_TOP_Y);

    s_lbl_unit = make_label(s_screen, &lv_font_montserrat_24, CURR_TEMP_X, FORECAST_TOP_Y, 0, " C");
    ui_enable_celsius_marker(s_lbl_unit);

    s_lbl_curr_icon = make_label(s_screen, &qweather_icons_36, CURR_ICON_X, FORECAST_TOP_Y, 42, "");

    s_lbl_curr_text = make_label(s_screen, &zh_font_16, CURR_TEXT_X, FORECAST_TOP_Y, 92, "--");

    // Today range: use zh_font_16 so "今日" renders, C drawn by marker
    s_lbl_today_range = make_label(s_screen, &zh_font_16,
                                   TODAY_RANGE_X, FORECAST_TOP_Y, 134, "--");
    ui_enable_celsius_marker(s_lbl_today_range);

    // === Forecast cards ===
    // Place all labels at top-left first; actual layout done in render() after real text is set
    for (int i = 0; i < 6; i++) {
        int cx = CARD_X[i];
        CardUi& c = s_cards[i];

        c.date = make_label(s_screen, &zh_font_16,
            cx, FORECAST_TOP_Y, CARD_W, "周X\nXX", LV_TEXT_ALIGN_CENTER);
        lv_label_set_long_mode(c.date, LV_LABEL_LONG_WRAP);

        c.icon = make_label(s_screen, &qweather_icons_36,
            cx, FORECAST_TOP_Y, CARD_W, "", LV_TEXT_ALIGN_CENTER);

        c.text = make_label(s_screen, &zh_font_16,
            cx, FORECAST_TOP_Y, CARD_W, "--", LV_TEXT_ALIGN_CENTER);
        lv_label_set_long_mode(c.text, LV_LABEL_LONG_WRAP);

        c.range = make_label(s_screen, &lv_font_montserrat_14,
            cx, FORECAST_TOP_Y, CARD_W, "-/-", LV_TEXT_ALIGN_CENTER);
    }

    // === Separator line ===
    lv_obj_t* line = lv_obj_create(s_screen);
    lv_obj_set_size(line, DETAIL_LINE_W, 2);
    lv_obj_set_pos(line, DETAIL_LINE_X, DETAIL_LINE_Y);
    lv_obj_set_style_bg_color(line, lv_color_black(), 0);
    lv_obj_set_style_pad_all(line, 0, 0);
    lv_obj_set_style_border_width(line, 0, 0);

    // === Detail row 1 (Y=202): AQI | Humidity | Wind ===
    s_lbl_air      = make_label(s_screen, &zh_font_16, COL1_X, DETAIL_TOP_Y,    110, "--");
    s_lbl_humidity = make_label(s_screen, &zh_font_16, COL2_X, DETAIL_TOP_Y,     86, "--");
    s_lbl_wind     = make_label(s_screen, &zh_font_16, COL3_X, DETAIL_TOP_Y,    123, "--");

    // === Detail row 2 (Y=224): Sunrise | Sunset | Sun Countdown ===
    s_lbl_sunrise       = make_label(s_screen, &zh_font_16, COL1_X, DETAIL_BOTTOM_Y, 110, "--");
    s_lbl_sunset        = make_label(s_screen, &zh_font_16, COL2_X, DETAIL_BOTTOM_Y,  98, "--");
    s_lbl_sun_countdown = make_label(s_screen, &zh_font_16, COL3_X, DETAIL_BOTTOM_Y, 123, "--");

    // === Alert (Y=246) ===
    s_lbl_alert = make_label(s_screen, &zh_font_16, COL1_X, ALERT_Y, 360, "");

    // === Advice (Y=272) ===
    s_lbl_advice = make_label(s_screen, &zh_font_16, COL1_X, ADVICE_Y, 360, "");
    lv_label_set_long_mode(s_lbl_advice, LV_LABEL_LONG_WRAP);
    return true;
}

void PageWeather::teardown(lv_obj_t* screen) {
    if (!screen || screen != s_screen) return;
    TopBar::destroy(screen);
    s_screen = nullptr;
    s_lbl_city = nullptr;
    s_lbl_temp = nullptr;
    s_lbl_unit = nullptr;
    s_lbl_curr_icon = nullptr;
    s_lbl_curr_text = nullptr;
    s_lbl_today_range = nullptr;
    for (int i = 0; i < 6; i++) s_cards[i] = CardUi();
    s_lbl_air = nullptr;
    s_lbl_humidity = nullptr;
    s_lbl_wind = nullptr;
    s_lbl_sunrise = nullptr;
    s_lbl_sunset = nullptr;
    s_lbl_sun_countdown = nullptr;
    s_lbl_alert = nullptr;
    s_lbl_advice = nullptr;
    last_version_ = UINT32_MAX;
    sr_today_[0] = '\0';
    ss_today_[0] = '\0';
    sr_tomorrow_[0] = '\0';
}

void PageWeather::render(const DataContext& ctx) {
    if (!s_screen) return;

    TopBar::update(ctx);

    if (!ctx.weatherValid) return;

    bool dataChanged = (ctx.weatherVersion != last_version_);
    if (dataChanged) last_version_ = ctx.weatherVersion;

    // === Sun countdown — updates every second, independent of weather version ===
    if (dataChanged) {
        strncpy(sr_today_, ctx.sunrise, 15); sr_today_[15] = 0;
        strncpy(ss_today_, ctx.sunset, 15); ss_today_[15] = 0;
        if (ctx.forecast[1].valid && ctx.forecast[1].sunrise[0]) {
            strncpy(sr_tomorrow_, ctx.forecast[1].sunrise, 15); sr_tomorrow_[15] = 0;
        } else {
            strncpy(sr_tomorrow_, sr_today_, 15); sr_tomorrow_[15] = 0;
        }
    }
    char countdown[32];
    format_sun_countdown(ctx.local, sr_today_, ss_today_, sr_tomorrow_, countdown, sizeof(countdown));
    lv_label_set_text(s_lbl_sun_countdown, countdown);

    if (!dataChanged) return;

    char buf[256];
    char iconUtf8[5];

    // === Current conditions: set all texts first, layout done below ===
    lv_label_set_text(s_lbl_city, ctx.weatherCity[0] ? ctx.weatherCity : "--");

    snprintf(buf, sizeof(buf), "%.0f", ctx.weatherTemp);
    lv_label_set_text(s_lbl_temp, buf);

    encode_icon_utf8(iconUtf8, weather_icon_codepoint(ctx.weatherIcon));
    lv_label_set_text(s_lbl_curr_icon, iconUtf8);

    lv_label_set_text(s_lbl_curr_text, ctx.weatherDesc[0] ? ctx.weatherDesc : "--");

    if (ctx.weatherTempMax != 0.0f || ctx.weatherTempMin != 0.0f) {
        snprintf(buf, sizeof(buf), "今日 %.0f/%.0f  C",
            ctx.weatherTempMin, ctx.weatherTempMax);
        lv_label_set_text(s_lbl_today_range, buf);
    } else {
        lv_label_set_text(s_lbl_today_range, "--");
    }

    // --- Measure + layout left column (4 rows) ---
    lv_obj_refr_size(s_lbl_city);
    lv_obj_refr_size(s_lbl_temp);
    lv_obj_refr_size(s_lbl_unit);
    lv_obj_refr_size(s_lbl_curr_icon);
    lv_obj_refr_size(s_lbl_curr_text);
    lv_obj_refr_size(s_lbl_today_range);

    int city_h  = lv_obj_get_height(s_lbl_city);
    int temp_h  = lv_obj_get_height(s_lbl_temp);
    int unit_h  = lv_obj_get_height(s_lbl_unit);
    int icon_h  = lv_obj_get_height(s_lbl_curr_icon);
    int text_h  = lv_obj_get_height(s_lbl_curr_text);
    int range_h = lv_obj_get_height(s_lbl_today_range);

    if (city_h  == 0) city_h  = zh_font_16.line_height;
    if (temp_h  == 0) temp_h  = lv_font_montserrat_48.line_height;
    if (unit_h  == 0) unit_h  = lv_font_montserrat_24.line_height;
    if (icon_h  == 0) icon_h  = qweather_icons_36.line_height;
    if (text_h  == 0) text_h  = zh_font_16.line_height;
    if (range_h == 0) range_h = zh_font_16.line_height;

    int row1_h = city_h;
    int row2_h = (temp_h > unit_h) ? temp_h : unit_h;
    int row3_h = (icon_h > text_h) ? icon_h : text_h;
    int row4_h = range_h;
    int sum_rows = row1_h + row2_h + row3_h + row4_h;

    int available = FORECAST_BOTTOM_Y - FORECAST_TOP_Y - FORECAST_PAD * 2;
    int gap = (available - sum_rows) / 5;
    if (gap < 2) gap = 2;

    static bool s_left_logged = false;
    if (!s_left_logged) {
        Serial.printf("[Left] heights: city=%d temp=%d unit=%d icon=%d text=%d range=%d\n",
            city_h, temp_h, unit_h, icon_h, text_h, range_h);
        Serial.printf("[Left] rows: r1=%d r2=%d r3=%d r4=%d sum=%d avail=%d gap=%d\n",
            row1_h, row2_h, row3_h, row4_h, sum_rows, available, gap);
        s_left_logged = true;
    }

    int y = FORECAST_TOP_Y + FORECAST_PAD + gap;
    lv_obj_set_pos(s_lbl_city, CURR_CITY_X, y);
    y += row1_h + gap;

    lv_obj_set_pos(s_lbl_temp, CURR_TEMP_X, y + (row2_h - temp_h) / 2);
    lv_obj_set_pos(s_lbl_unit, CURR_TEMP_X + lv_obj_get_width(s_lbl_temp),
                               y + (row2_h - unit_h) / 2);
    y += row2_h + gap;

    lv_obj_set_pos(s_lbl_curr_icon, CURR_ICON_X, y + (row3_h - icon_h) / 2);
    lv_obj_set_pos(s_lbl_curr_text, CURR_TEXT_X, y + (row3_h - text_h) / 2);
    y += row3_h + gap;

    lv_obj_set_pos(s_lbl_today_range, TODAY_RANGE_X, y);

    // === Forecast cards ===
    for (int i = 0; i < 6; i++) {
        CardUi& c = s_cards[i];
        if (!ctx.forecast[i].valid) {
            lv_label_set_text(c.date, "");
            lv_label_set_text(c.icon, "");
            lv_label_set_text(c.text, "");
            lv_label_set_text(c.range, "");
            continue;
        }
        snprintf(buf, sizeof(buf), "%s\n%d",
            weekday_from_date(ctx.forecast[i].date),
            atoi(ctx.forecast[i].date + 8));
        lv_label_set_text(c.date, buf);

        encode_icon_utf8(iconUtf8, weather_icon_codepoint(ctx.forecast[i].icon));
        lv_label_set_text(c.icon, iconUtf8);

        lv_label_set_text(c.text, ctx.forecast[i].desc);

        snprintf(buf, sizeof(buf), "%.0f/%.0f",
            ctx.forecast[i].tempMin, ctx.forecast[i].tempMax);
        lv_label_set_text(c.range, buf);
    }

    // --- Fixed heights + even spacing ---
    {
    const int date_h     = zh_font_16.line_height * 2;
    const int icon_h     = qweather_icons_36.line_height;
    const int fc_text_h  = zh_font_16.line_height * 2;     // 预留两行 "雨夹雪"
    const int fc_range_h = lv_font_montserrat_14.line_height;

    int fc_available = FORECAST_BOTTOM_Y - FORECAST_TOP_Y - FORECAST_PAD * 2;
    int fc_gap = (fc_available - date_h - icon_h - fc_text_h - fc_range_h) / 5;
    if (fc_gap < 4) fc_gap = 4;

    static bool s_layout_logged = false;
    if (!s_layout_logged) {
        Serial.printf("[Forecast] area: Y=%d~%d avail=%d pad=%d\n",
            FORECAST_TOP_Y, FORECAST_BOTTOM_Y, fc_available, FORECAST_PAD);
        int total = date_h + icon_h + fc_text_h + fc_range_h;
        Serial.printf("[Forecast] heights: date=%d icon=%d text=%d range=%d total=%d gap=%d\n",
            date_h, icon_h, fc_text_h, fc_range_h, total, fc_gap);
        int y = FORECAST_TOP_Y + FORECAST_PAD + fc_gap;
        Serial.printf("[Forecast] Y positions: date=%d icon=%d text=%d range=%d\n",
            y, y + date_h + fc_gap, y + date_h + fc_gap + icon_h + fc_gap,
            y + date_h + fc_gap + icon_h + fc_gap + fc_text_h + fc_gap);
        s_layout_logged = true;
    }

    for (int i = 0; i < 6; i++) {
        CardUi& c = s_cards[i];
        int cx = CARD_X[i];
        int y = FORECAST_TOP_Y + FORECAST_PAD + fc_gap;
        lv_obj_set_pos(c.date, cx, y);
        y += date_h + fc_gap;
        lv_obj_set_pos(c.icon, cx, y);
        y += icon_h + fc_gap;
        lv_obj_set_pos(c.text, cx, y);
        y += fc_text_h + fc_gap;
        lv_obj_set_pos(c.range, cx, y);
    }
    }

    // === AQI ===
    if (ctx.air.valid && ctx.air.aqi[0]) {
        char catClean[24];
        strip_pollution_suffix(catClean, sizeof(catClean), ctx.air.category);
        snprintf(buf, sizeof(buf), "AQI %s %s", ctx.air.aqi, catClean);
    } else {
        snprintf(buf, sizeof(buf), "AQI --");
    }
    lv_label_set_text(s_lbl_air, buf);

    // === Humidity (参考项目：优先 forecast[0].humidity，fallback weather.humidity) ===
    int hum = 0;
    if (ctx.forecast[0].valid && ctx.forecast[0].humidity > 0) {
        hum = ctx.forecast[0].humidity;
    } else {
        hum = (int)ctx.weatherHumidity;
    }
    snprintf(buf, sizeof(buf), "湿度 %d%%", hum);
    lv_label_set_text(s_lbl_humidity, buf);

    // === Wind ===
    if (ctx.forecast[0].valid && ctx.forecast[0].windDir[0]) {
        snprintf(buf, sizeof(buf), "%s %s级",
            ctx.forecast[0].windDir,
            ctx.forecast[0].windScale[0] ? ctx.forecast[0].windScale : "--");
    } else {
        snprintf(buf, sizeof(buf), "-- --级");
    }
    lv_label_set_text(s_lbl_wind, buf);

    // === Sunrise ===
    snprintf(buf, sizeof(buf), "日出 %s",
        ctx.sunrise[0] ? ctx.sunrise : "--:--");
    lv_label_set_text(s_lbl_sunrise, buf);

    // === Sunset ===
    snprintf(buf, sizeof(buf), "日落 %s",
        ctx.sunset[0] ? ctx.sunset : "--:--");
    lv_label_set_text(s_lbl_sunset, buf);

    // === Alert: 只取最严重的一个 (参考项目策略) ===
    if (ctx.alert.active && ctx.alert.count > 0 && ctx.alert.titles[0][0]) {
        snprintf(buf, sizeof(buf), "预警 %s", ctx.alert.titles[0]);
        lv_label_set_text(s_lbl_alert, buf);
    } else {
        lv_label_set_text(s_lbl_alert, "");
    }

    // === Advice ===
    if (ctx.forecast[0].valid) {
        int advice_hum = ctx.forecast[0].humidity > 0 ? ctx.forecast[0].humidity : (int)ctx.weatherHumidity;
        lv_label_set_text(s_lbl_advice, advice_for_day(ctx.forecast[0], advice_hum));
    } else {
        lv_label_set_text(s_lbl_advice, "");
    }
}