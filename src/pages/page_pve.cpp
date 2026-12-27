#include "page_pve.h"
#include <Arduino.h>
#include <include/lvgl/widgets/lv_canvas.h>
#include "../hal/top_bar.h"
#include "../hal/dseg_render.h"
#include "../assets/pve_icons.h"

extern lv_font_t zh_font_16;

namespace {

constexpr int kPageW = 400;
constexpr int kPageH = 276;
constexpr int kTopBarH = 24;

constexpr int kCardW = 184;
constexpr int kCardH = 66;
constexpr int kCardSlotX[4] = {12, 204, 12, 204};
constexpr int kCardSlotY[4] = {108, 108, 180, 180};

constexpr int kMetricBarInnerW = 106;
constexpr int kCardBarInnerW = 108;

struct CardUi {
    lv_obj_t* card = nullptr;
    lv_obj_t* play_canvas = nullptr;
    uint8_t* play_buf = nullptr;
    lv_obj_t* type_canvas = nullptr;
    uint8_t* type_buf = nullptr;
    lv_obj_t* name = nullptr;
    lv_obj_t* vmid = nullptr;
    lv_obj_t* cpu_canvas = nullptr;
    uint8_t* cpu_buf = nullptr;
    lv_obj_t* cpu_fill = nullptr;
    lv_obj_t* cpu_pct = nullptr;
    lv_obj_t* mem_canvas = nullptr;
    uint8_t* mem_buf = nullptr;
    lv_obj_t* mem_fill = nullptr;
    lv_obj_t* mem_pct = nullptr;
};

static lv_obj_t* s_screen = nullptr;
static lv_obj_t* s_root = nullptr;

static lv_obj_t* s_node_canvas = nullptr;
static uint8_t* s_node_buf = nullptr;
static lv_obj_t* s_node_label = nullptr;

static lv_obj_t* s_sync_canvas = nullptr;
static uint8_t* s_sync_buf = nullptr;
static lv_obj_t* s_synced_label = nullptr;

static lv_obj_t* s_offline_badge = nullptr;
static lv_obj_t* s_offline_alert_canvas = nullptr;
static uint8_t* s_offline_alert_buf = nullptr;
static lv_obj_t* s_offline_label = nullptr;
static lv_obj_t* s_offline_age = nullptr;

static lv_obj_t* s_token_badge = nullptr;
static lv_obj_t* s_token_alert_canvas = nullptr;
static uint8_t* s_token_alert_buf = nullptr;
static lv_obj_t* s_token_label = nullptr;

static lv_obj_t* s_unsynced_label = nullptr;

static lv_obj_t* s_cpu_icon_canvas = nullptr;
static uint8_t* s_cpu_icon_buf = nullptr;
static lv_obj_t* s_cpu_label = nullptr;
static lv_obj_t* s_cpu_value = nullptr;
static lv_obj_t* s_cpu_fill = nullptr;

static lv_obj_t* s_mem_icon_canvas = nullptr;
static uint8_t* s_mem_icon_buf = nullptr;
static lv_obj_t* s_mem_label = nullptr;
static lv_obj_t* s_mem_value = nullptr;
static lv_obj_t* s_mem_fill = nullptr;

static lv_obj_t* s_uptime_icon_canvas = nullptr;
static uint8_t* s_uptime_icon_buf = nullptr;
static lv_obj_t* s_uptime_label = nullptr;
static lv_obj_t* s_load_label = nullptr;

static CardUi s_cards[4];

static lv_obj_t* s_footer_marker_canvas = nullptr;
static uint8_t* s_footer_marker_buf = nullptr;
static lv_obj_t* s_footer_text = nullptr;
static lv_obj_t* s_footer_db_canvas = nullptr;
static uint8_t* s_footer_db_buf = nullptr;
static lv_obj_t* s_footer_rootfs = nullptr;

static lv_obj_t* s_hint_label = nullptr;

static lv_obj_t* make_box(lv_obj_t* parent, int x, int y, int w, int h,
                         bool black_fill, bool border) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, black_fill ? lv_color_black() : lv_color_white(), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, border ? 1 : 0, 0);
    lv_obj_set_style_border_color(obj, lv_color_black(), 0);
    lv_obj_set_style_radius(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_style_outline_width(obj, 0, 0);
    lv_obj_set_scrollable(obj, false);
    return obj;
}

static lv_obj_t* make_label(lv_obj_t* parent, const lv_font_t* font, const char* text,
                            int x, int y, int w, int h, lv_text_align_t align,
                            bool long_dots = false) {
    lv_obj_t* lbl = lv_label_create(parent);
    lv_obj_set_pos(lbl, x, y);
    lv_obj_set_size(lbl, w, h);
    lv_obj_set_style_text_font(lbl, font, 0);
    lv_obj_set_style_text_color(lbl, lv_color_black(), 0);
    lv_obj_set_style_text_align(lbl, align, 0);
    lv_obj_set_style_bg_opa(lbl, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(lbl, 0, 0);
    lv_obj_set_style_radius(lbl, 0, 0);
    lv_obj_set_style_pad_all(lbl, 0, 0);
    lv_obj_set_style_shadow_width(lbl, 0, 0);
    lv_obj_set_style_outline_width(lbl, 0, 0);
    lv_label_set_long_mode(lbl, long_dots ? LV_LABEL_LONG_DOT : LV_LABEL_LONG_CLIP);
    lv_label_set_text(lbl, text);
    return lbl;
}

static void make_canvas(lv_obj_t* parent, lv_obj_t** out, uint8_t** buf,
                        int w, int h, int x, int y) {
    *buf = new uint8_t[w * h * 2];
    *out = lv_canvas_create(parent);
    lv_canvas_set_buffer(*out, *buf, w, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(*out, x, y);
    lv_obj_set_style_border_width(*out, 0, 0);
    lv_obj_set_style_radius(*out, 0, 0);
    lv_obj_set_style_pad_all(*out, 0, 0);
    lv_obj_set_style_shadow_width(*out, 0, 0);
    lv_obj_set_style_outline_width(*out, 0, 0);
}

static void draw_icon(lv_obj_t* canvas, const uint8_t* bits,
                      int w, int h, int bpr, bool white_on_black = false) {
    if (!canvas || !bits) return;
    lv_canvas_fill_bg(canvas,
                      white_on_black ? lv_color_black() : lv_color_white(),
                      LV_OPA_COVER);
    draw_bitmap(canvas, bits, w, h, bpr, 0, 0,
                white_on_black ? lv_color_white() : lv_color_black());
    lv_obj_invalidate(canvas);
}

static void make_bar(lv_obj_t* parent, int track_x, int track_y,
                     int fill_x, int fill_y, int w, int h, lv_obj_t** fill_out) {
    make_box(parent, track_x, track_y, w, h, false, true);
    lv_obj_t* fill = make_box(parent, fill_x, fill_y, w - 2, h - 2, true, false);
    lv_obj_set_width(fill, 0);
    lv_obj_set_hidden(fill, true);
    *fill_out = fill;
}

static int clamp_pct(int pct) {
    if (pct < 0) return 0;
    if (pct > 100) return 100;
    return pct;
}

static int bar_width(int inner_w, int pct) {
    pct = clamp_pct(pct);
    if (pct <= 0) return 0;
    int width = (inner_w * pct + 50) / 100;
    if (width < 1) width = 1;
    if (width > inner_w) width = inner_w;
    return width;
}

static void set_bar(lv_obj_t* fill, int width) {
    if (!fill) return;
    if (width <= 0) {
        lv_obj_set_width(fill, 0);
        lv_obj_set_hidden(fill, true);
    } else {
        lv_obj_set_width(fill, width);
        lv_obj_set_hidden(fill, false);
    }
    lv_obj_invalidate(fill);
}

static bool has_non_ascii(const char* text) {
    if (!text) return false;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(text); *p; ++p) {
        if (*p >= 0x80) return true;
    }
    return false;
}

static void format_uptime(uint32_t sec, char* out, size_t out_len) {
    uint32_t days = sec / 86400;
    if (days >= 1) {
        uint32_t hours = (sec % 86400) / 3600;
        snprintf(out, out_len, "%u天%u时", static_cast<unsigned>(days),
                 static_cast<unsigned>(hours));
        return;
    }
    uint32_t hours = sec / 3600;
    if (hours >= 1) {
        uint32_t minutes = (sec % 3600) / 60;
        snprintf(out, out_len, "%u时%u分", static_cast<unsigned>(hours),
                 static_cast<unsigned>(minutes));
        return;
    }
    snprintf(out, out_len, "%u分", static_cast<unsigned>(sec / 60));
}

static void format_age(uint32_t elapsed_ms, char* out, size_t out_len) {
    uint32_t sec = elapsed_ms / 1000;
    if (sec < 60) {
        snprintf(out, out_len, "刚刚");
    } else if (sec < 3600) {
        snprintf(out, out_len, "%u分钟前", static_cast<unsigned>(sec / 60));
    } else if (sec < 86400) {
        snprintf(out, out_len, "%u小时前", static_cast<unsigned>(sec / 3600));
    } else {
        snprintf(out, out_len, "%u天前", static_cast<unsigned>(sec / 86400));
    }
}

static void setup_header() {
    make_canvas(s_root, &s_node_canvas, &s_node_buf,
                IMG_PVE_SERVER_20_WIDTH, IMG_PVE_SERVER_20_HEIGHT, 12, 10);
    draw_icon(s_node_canvas, img_pve_server_20_bits,
              IMG_PVE_SERVER_20_WIDTH, IMG_PVE_SERVER_20_HEIGHT,
              IMG_PVE_SERVER_20_BYTES_PER_ROW);

    s_node_label = make_label(s_root, &lv_font_montserrat_20, "--",
                              36, 6, 120, 28, LV_TEXT_ALIGN_LEFT, true);

    make_canvas(s_root, &s_sync_canvas, &s_sync_buf,
                IMG_PVE_CHECK_14_WIDTH, IMG_PVE_CHECK_14_HEIGHT, 322, 13);
    draw_icon(s_sync_canvas, img_pve_check_14_bits,
              IMG_PVE_CHECK_14_WIDTH, IMG_PVE_CHECK_14_HEIGHT,
              IMG_PVE_CHECK_14_BYTES_PER_ROW);
    s_synced_label = make_label(s_root, &zh_font_16, "已同步",
                                340, 9, 48, 22, LV_TEXT_ALIGN_RIGHT);

    s_offline_badge = make_box(s_root, 256, 9, 62, 22, true, false);
    make_canvas(s_root, &s_offline_alert_canvas, &s_offline_alert_buf,
                IMG_PVE_ALERT_WHITE_16_WIDTH, IMG_PVE_ALERT_WHITE_16_HEIGHT, 262, 12);
    draw_icon(s_offline_alert_canvas, img_pve_alert_white_16_bits,
              IMG_PVE_ALERT_WHITE_16_WIDTH, IMG_PVE_ALERT_WHITE_16_HEIGHT,
              IMG_PVE_ALERT_WHITE_16_BYTES_PER_ROW, true);
    s_offline_label = make_label(s_root, &zh_font_16, "离线",
                                 281, 9, 32, 22, LV_TEXT_ALIGN_LEFT);
    lv_obj_set_style_text_color(s_offline_label, lv_color_white(), 0);
    s_offline_age = make_label(s_root, &zh_font_16, "",
                               324, 9, 64, 22, LV_TEXT_ALIGN_RIGHT);

    s_token_badge = make_box(s_root, 294, 9, 94, 22, true, false);
    make_canvas(s_root, &s_token_alert_canvas, &s_token_alert_buf,
                IMG_PVE_ALERT_WHITE_16_WIDTH, IMG_PVE_ALERT_WHITE_16_HEIGHT, 300, 12);
    draw_icon(s_token_alert_canvas, img_pve_alert_white_16_bits,
              IMG_PVE_ALERT_WHITE_16_WIDTH, IMG_PVE_ALERT_WHITE_16_HEIGHT,
              IMG_PVE_ALERT_WHITE_16_BYTES_PER_ROW, true);
    s_token_label = make_label(s_root, &zh_font_16, "令牌无效",
                               319, 9, 64, 22, LV_TEXT_ALIGN_LEFT);
    lv_obj_set_style_text_color(s_token_label, lv_color_white(), 0);

    s_unsynced_label = make_label(s_root, &zh_font_16, "未同步",
                                  340, 9, 48, 22, LV_TEXT_ALIGN_RIGHT);
}

static void setup_metrics() {
    make_box(s_root, 12, 38, 120, 64, false, true);
    make_canvas(s_root, &s_cpu_icon_canvas, &s_cpu_icon_buf,
                IMG_PVE_CHIP_16_WIDTH, IMG_PVE_CHIP_16_HEIGHT, 18, 42);
    draw_icon(s_cpu_icon_canvas, img_pve_chip_16_bits,
              IMG_PVE_CHIP_16_WIDTH, IMG_PVE_CHIP_16_HEIGHT,
              IMG_PVE_CHIP_16_BYTES_PER_ROW);
    s_cpu_label = make_label(s_root, &lv_font_montserrat_14, "CPU",
                             38, 40, 60, 20, LV_TEXT_ALIGN_LEFT);
    s_cpu_value = make_label(s_root, &lv_font_montserrat_24, "--",
                             18, 60, 108, 30, LV_TEXT_ALIGN_LEFT);
    make_bar(s_root, 18, 92, 19, 93, 108, 6, &s_cpu_fill);

    make_box(s_root, 140, 38, 120, 64, false, true);
    make_canvas(s_root, &s_mem_icon_canvas, &s_mem_icon_buf,
                IMG_PVE_MEMORY_16_WIDTH, IMG_PVE_MEMORY_16_HEIGHT, 146, 42);
    draw_icon(s_mem_icon_canvas, img_pve_memory_16_bits,
              IMG_PVE_MEMORY_16_WIDTH, IMG_PVE_MEMORY_16_HEIGHT,
              IMG_PVE_MEMORY_16_BYTES_PER_ROW);
    s_mem_label = make_label(s_root, &lv_font_montserrat_14, "RAM",
                             166, 40, 60, 20, LV_TEXT_ALIGN_LEFT);
    s_mem_value = make_label(s_root, &lv_font_montserrat_24, "--",
                             146, 60, 108, 30, LV_TEXT_ALIGN_LEFT);
    make_bar(s_root, 146, 92, 147, 93, 108, 6, &s_mem_fill);

    make_box(s_root, 268, 38, 120, 64, false, true);
    make_canvas(s_root, &s_uptime_icon_canvas, &s_uptime_icon_buf,
                IMG_PVE_CLOCK_16_WIDTH, IMG_PVE_CLOCK_16_HEIGHT, 274, 43);
    draw_icon(s_uptime_icon_canvas, img_pve_clock_16_bits,
              IMG_PVE_CLOCK_16_WIDTH, IMG_PVE_CLOCK_16_HEIGHT,
              IMG_PVE_CLOCK_16_BYTES_PER_ROW);
    s_uptime_label = make_label(s_root, &zh_font_16, "--",
                                294, 40, 88, 22, LV_TEXT_ALIGN_LEFT);
    s_load_label = make_label(s_root, &zh_font_16, "--",
                              274, 68, 108, 22, LV_TEXT_ALIGN_LEFT);
}

static void setup_cards() {
    for (int i = 0; i < 4; ++i) {
        CardUi& c = s_cards[i];
        c.card = make_box(s_root, kCardSlotX[i], kCardSlotY[i], kCardW, kCardH, false, true);

        // LVGL positions children relative to the content box (inside the 1px
        // border); subtract 1px so card children match the spec's page coords.
        const int ox = -1;
        const int oy = -1;

        make_canvas(c.card, &c.play_canvas, &c.play_buf,
                    IMG_PVE_PLAY_12_WIDTH, IMG_PVE_PLAY_12_HEIGHT, 6 + ox, 9 + oy);
        draw_icon(c.play_canvas, img_pve_play_12_bits,
                  IMG_PVE_PLAY_12_WIDTH, IMG_PVE_PLAY_12_HEIGHT,
                  IMG_PVE_PLAY_12_BYTES_PER_ROW);

        make_canvas(c.card, &c.type_canvas, &c.type_buf,
                    IMG_PVE_MONITOR_16_WIDTH, IMG_PVE_MONITOR_16_HEIGHT, 22 + ox, 7 + oy);

        c.name = make_label(c.card, &lv_font_montserrat_18, "",
                            42 + ox, 4 + oy, 104, 22, LV_TEXT_ALIGN_LEFT, true);
        c.vmid = make_label(c.card, &lv_font_montserrat_12, "",
                            150 + ox, 4 + oy, 28, 22, LV_TEXT_ALIGN_RIGHT);

        make_canvas(c.card, &c.cpu_canvas, &c.cpu_buf,
                    IMG_PVE_CHIP_14_WIDTH, IMG_PVE_CHIP_14_HEIGHT, 6 + ox, 30 + oy);
        draw_icon(c.cpu_canvas, img_pve_chip_14_bits,
                  IMG_PVE_CHIP_14_WIDTH, IMG_PVE_CHIP_14_HEIGHT,
                  IMG_PVE_CHIP_14_BYTES_PER_ROW);
        make_bar(c.card, 24 + ox, 34 + oy, 25 + ox, 35 + oy, 110, 6, &c.cpu_fill);
        c.cpu_pct = make_label(c.card, &lv_font_montserrat_14, "",
                               138 + ox, 28 + oy, 40, 18, LV_TEXT_ALIGN_RIGHT);

        make_canvas(c.card, &c.mem_canvas, &c.mem_buf,
                    IMG_PVE_MEMORY_14_WIDTH, IMG_PVE_MEMORY_14_HEIGHT, 6 + ox, 48 + oy);
        draw_icon(c.mem_canvas, img_pve_memory_14_bits,
                  IMG_PVE_MEMORY_14_WIDTH, IMG_PVE_MEMORY_14_HEIGHT,
                  IMG_PVE_MEMORY_14_BYTES_PER_ROW);
        make_bar(c.card, 24 + ox, 52 + oy, 25 + ox, 53 + oy, 110, 6, &c.mem_fill);
        c.mem_pct = make_label(c.card, &lv_font_montserrat_14, "",
                               138 + ox, 46 + oy, 40, 18, LV_TEXT_ALIGN_RIGHT);
    }
}

static void setup_footer() {
    make_canvas(s_root, &s_footer_marker_canvas, &s_footer_marker_buf,
                IMG_PVE_STOP_12_WIDTH, IMG_PVE_STOP_12_HEIGHT, 12, 255);
    s_footer_text = make_label(s_root, &zh_font_16, "",
                               28, 250, 292, 22, LV_TEXT_ALIGN_LEFT, true);

    make_canvas(s_root, &s_footer_db_canvas, &s_footer_db_buf,
                IMG_PVE_DATABASE_16_WIDTH, IMG_PVE_DATABASE_16_HEIGHT, 328, 253);
    draw_icon(s_footer_db_canvas, img_pve_database_16_bits,
              IMG_PVE_DATABASE_16_WIDTH, IMG_PVE_DATABASE_16_HEIGHT,
              IMG_PVE_DATABASE_16_BYTES_PER_ROW);
    s_footer_rootfs = make_label(s_root, &lv_font_montserrat_14, "--",
                                 348, 250, 40, 22, LV_TEXT_ALIGN_RIGHT);

    s_hint_label = make_label(s_root, &zh_font_16, "等待首次同步",
                              0, 166, 400, 22, LV_TEXT_ALIGN_CENTER);
}

} // namespace

PagePVE::PagePVE() {}

void PagePVE::setup() {
    if (_setupDone) return;
    _setupDone = true;

    s_screen = lv_screen_active();
    lv_obj_set_style_bg_color(s_screen, lv_color_white(), 0);
    lv_obj_set_style_text_color(s_screen, lv_color_black(), 0);
    lv_obj_set_style_pad_all(s_screen, 0, 0);
    lv_obj_set_style_border_width(s_screen, 0, 0);

    TopBar::create(s_screen, TopBar::kWeather);

    s_root = lv_obj_create(s_screen);
    lv_obj_set_pos(s_root, 0, kTopBarH);
    lv_obj_set_size(s_root, kPageW, kPageH);
    lv_obj_set_style_bg_color(s_root, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(s_root, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_root, 0, 0);
    lv_obj_set_style_radius(s_root, 0, 0);
    lv_obj_set_style_pad_all(s_root, 0, 0);
    lv_obj_set_style_shadow_width(s_root, 0, 0);
    lv_obj_set_style_outline_width(s_root, 0, 0);
    lv_obj_set_scrollable(s_root, false);

    setup_header();
    setup_metrics();
    setup_cards();
    setup_footer();
}

void PagePVE::render(const DataContext& ctx) {
    if (!s_screen) setup();
    TopBar::update(ctx);

    const auto& pve = ctx.pve;
    const auto& data = pve.data;

    const bool has_data = pve.valid;
    const bool synced = pve.lastOk;
    const bool token_invalid = pve.tokenInvalid;
    const bool offline = has_data && !synced && !token_invalid;
    const bool unsynced = !synced && !token_invalid && !offline;

    char buf[192];

    // === Header ===
    lv_label_set_text(s_node_label,
                      (has_data && data.node[0]) ? data.node : "--");

    lv_obj_set_hidden(s_sync_canvas, !synced);
    lv_obj_set_hidden(s_synced_label, !synced);

    lv_obj_set_hidden(s_offline_badge, !offline);
    lv_obj_set_hidden(s_offline_alert_canvas, !offline);
    lv_obj_set_hidden(s_offline_label, !offline);
    lv_obj_set_hidden(s_offline_age, !offline);
    if (offline) {
        format_age(millis() - pve.lastSuccessMs, buf, sizeof(buf));
        lv_label_set_text(s_offline_age, buf);
    }

    lv_obj_set_hidden(s_token_badge, !token_invalid);
    lv_obj_set_hidden(s_token_alert_canvas, !token_invalid);
    lv_obj_set_hidden(s_token_label, !token_invalid);

    lv_obj_set_hidden(s_unsynced_label, !unsynced);

    // === Metrics ===
    if (has_data) {
        int cpu_pct = clamp_pct(data.cpuPct);
        int mem_pct = clamp_pct(data.memPct);

        snprintf(buf, sizeof(buf), "%d%%", cpu_pct);
        lv_label_set_text(s_cpu_value, buf);
        set_bar(s_cpu_fill, bar_width(kMetricBarInnerW, cpu_pct));

        snprintf(buf, sizeof(buf), "%d%%", mem_pct);
        lv_label_set_text(s_mem_value, buf);
        set_bar(s_mem_fill, bar_width(kMetricBarInnerW, mem_pct));

        format_uptime(data.uptimeSec, buf, sizeof(buf));
        lv_label_set_text(s_uptime_label, buf);

        snprintf(buf, sizeof(buf), "%d核 负载%.2f", data.cores,
                 static_cast<double>(data.load1));
        lv_label_set_text(s_load_label, buf);
    } else {
        lv_label_set_text(s_cpu_value, "--");
        lv_label_set_text(s_mem_value, "--");
        lv_label_set_text(s_uptime_label, "--");
        lv_label_set_text(s_load_label, "--");
        set_bar(s_cpu_fill, 0);
        set_bar(s_mem_fill, 0);
    }

    // === Guest cards ===
    const bool show_cards = has_data && data.runningTotal > 0;
    for (int i = 0; i < 4; ++i) {
        CardUi& c = s_cards[i];
        bool visible = show_cards && i < data.guestCount;
        lv_obj_set_hidden(c.card, !visible);
        if (!visible) continue;

        const auto& g = data.guests[i];
        const char* name = g.name[0] ? g.name : "--";
        const lv_font_t* name_font = has_non_ascii(name) ? &zh_font_16 : &lv_font_montserrat_18;
        lv_obj_set_style_text_font(c.name, name_font, 0);
        lv_label_set_text(c.name, name);

        snprintf(buf, sizeof(buf), "%d", g.vmid);
        lv_label_set_text(c.vmid, buf);

        int cpu_pct = clamp_pct(g.cpuPct);
        int mem_pct = clamp_pct(g.memPct);
        snprintf(buf, sizeof(buf), "%d%%", cpu_pct);
        lv_label_set_text(c.cpu_pct, buf);
        set_bar(c.cpu_fill, bar_width(kCardBarInnerW, cpu_pct));

        snprintf(buf, sizeof(buf), "%d%%", mem_pct);
        lv_label_set_text(c.mem_pct, buf);
        set_bar(c.mem_fill, bar_width(kCardBarInnerW, mem_pct));

        if (strcmp(g.type, "qemu") == 0) {
            draw_icon(c.type_canvas, img_pve_monitor_16_bits,
                      IMG_PVE_MONITOR_16_WIDTH, IMG_PVE_MONITOR_16_HEIGHT,
                      IMG_PVE_MONITOR_16_BYTES_PER_ROW);
        } else {
            draw_icon(c.type_canvas, img_pve_cube_16_bits,
                      IMG_PVE_CUBE_16_WIDTH, IMG_PVE_CUBE_16_HEIGHT,
                      IMG_PVE_CUBE_16_BYTES_PER_ROW);
        }
    }

    // === Center hint ===
    if (!has_data) {
        lv_label_set_text(s_hint_label, "等待首次同步");
        lv_obj_set_hidden(s_hint_label, false);
    } else if (data.runningTotal == 0) {
        lv_label_set_text(s_hint_label, "没有运行中的虚拟机");
        lv_obj_set_hidden(s_hint_label, false);
    } else {
        lv_obj_set_hidden(s_hint_label, true);
    }

    // === Footer ===
    lv_obj_set_hidden(s_footer_marker_canvas, !has_data);
    lv_obj_set_hidden(s_footer_text, !has_data);
    if (has_data) {
        if (data.runningTotal > DataContext::kMaxPveSlots) {
            draw_icon(s_footer_marker_canvas, img_pve_play_12_bits,
                      IMG_PVE_PLAY_12_WIDTH, IMG_PVE_PLAY_12_HEIGHT,
                      IMG_PVE_PLAY_12_BYTES_PER_ROW);
            snprintf(buf, sizeof(buf), "运行%d台，另有%d台未显示",
                     data.runningTotal, data.runningTotal - DataContext::kMaxPveSlots);
            lv_label_set_text(s_footer_text, buf);
        } else {
            draw_icon(s_footer_marker_canvas, img_pve_stop_12_bits,
                      IMG_PVE_STOP_12_WIDTH, IMG_PVE_STOP_12_HEIGHT,
                      IMG_PVE_STOP_12_BYTES_PER_ROW);
            if (data.stoppedCount > 0) {
                snprintf(buf, sizeof(buf), "已停止%d：%s",
                         data.stoppedCount, data.stoppedNames);
            } else {
                snprintf(buf, sizeof(buf), "已停止0");
            }
            lv_label_set_text(s_footer_text, buf);
        }
    }

    if (has_data && data.rootfsValid) {
        snprintf(buf, sizeof(buf), "%d%%", clamp_pct(data.rootfsPct));
        lv_label_set_text(s_footer_rootfs, buf);
    } else {
        lv_label_set_text(s_footer_rootfs, "--");
    }
}
