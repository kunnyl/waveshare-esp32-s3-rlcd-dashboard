#include "page_synology.h"
#include <Arduino.h>
#include <include/lvgl/widgets/lv_canvas.h>
#include "../hal/top_bar.h"
#include "../hal/dseg_render.h"
#include "../assets/synology_icons.h"
#include "../hal/ui_celsius_marker.h"
#include "../core/mem_baseline.h"
#include "../core/canvas_buffer.h"

extern lv_font_t zh_font_16;

PageSynology::PageSynology() {}

static lv_obj_t* s_screen = nullptr;

static lv_obj_t* s_header_card = nullptr;
static lv_obj_t* s_header_icon_canvas = nullptr;
static CanvasBuffer s_header_icon_buf;
static lv_obj_t* s_lbl_title = nullptr;
static lv_obj_t* s_lbl_model = nullptr;
static lv_obj_t* s_lbl_uptime = nullptr;
static lv_obj_t* s_status_badge = nullptr;
static lv_obj_t* s_lbl_status = nullptr;

static lv_obj_t* s_cpu_card = nullptr;
static lv_obj_t* s_cpu_icon_canvas = nullptr;
static CanvasBuffer s_cpu_icon_buf;
static lv_obj_t* s_lbl_cpu_label = nullptr;
static lv_obj_t* s_lbl_cpu_val = nullptr;

static lv_obj_t* s_mem_card = nullptr;
static lv_obj_t* s_mem_icon_canvas = nullptr;
static CanvasBuffer s_mem_icon_buf;
static lv_obj_t* s_lbl_mem_label = nullptr;
static lv_obj_t* s_lbl_mem_val = nullptr;

static lv_obj_t* s_temp_card = nullptr;
static lv_obj_t* s_temp_icon_canvas = nullptr;
static CanvasBuffer s_temp_icon_buf;
static lv_obj_t* s_lbl_temp_label = nullptr;
static lv_obj_t* s_lbl_temp_val = nullptr;

static lv_obj_t* s_net_card = nullptr;
static lv_obj_t* s_net_icon_canvas = nullptr;
static CanvasBuffer s_net_icon_buf;
static lv_obj_t* s_net_down_canvas = nullptr;
static CanvasBuffer s_net_down_buf;
static lv_obj_t* s_net_up_canvas = nullptr;
static CanvasBuffer s_net_up_buf;
static lv_obj_t* s_lbl_net_label = nullptr;
static lv_obj_t* s_lbl_net_down = nullptr;
static lv_obj_t* s_lbl_net_up = nullptr;

static lv_obj_t* s_storage_card = nullptr;
static lv_obj_t* s_storage_icon_canvas = nullptr;
static CanvasBuffer s_storage_icon_buf;
static lv_obj_t* s_lbl_storage_title = nullptr;
static lv_obj_t* s_lbl_storage_health = nullptr;
static lv_obj_t* s_vol_label[3] = {nullptr, nullptr, nullptr};
static lv_obj_t* s_vol_track[3] = {nullptr, nullptr, nullptr};
static lv_obj_t* s_vol_fill[3] = {nullptr, nullptr, nullptr};
static lv_obj_t* s_vol_pct[3] = {nullptr, nullptr, nullptr};
static lv_obj_t* s_vol_cap[3] = {nullptr, nullptr, nullptr};
static lv_obj_t* s_vol_temp[3] = {nullptr, nullptr, nullptr};

static lv_obj_t* s_docker_card = nullptr;
static lv_obj_t* s_docker_icon_canvas = nullptr;
static CanvasBuffer s_docker_icon_buf;
static lv_obj_t* s_lbl_docker_title = nullptr;
static lv_obj_t* s_lbl_run = nullptr;
static lv_obj_t* s_lbl_stop = nullptr;
static lv_obj_t* s_lbl_err = nullptr;

static void make_card(lv_obj_t* parent, int x, int y, int w, int h, lv_obj_t** out) {
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, w, h);
    lv_obj_set_style_bg_color(card, lv_color_white(), 0);
    lv_obj_set_style_border_color(card, lv_color_black(), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 6, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_text_font(card, &zh_font_16, 0);
    lv_obj_set_style_text_color(card, lv_color_black(), 0);
    *out = card;
}

static bool make_canvas(lv_obj_t* parent, lv_obj_t** out, CanvasBuffer* buf, int w, int h, int x, int y) {
    *out = nullptr;
    if (!canvasBufferAlloc(buf, w, h, LV_COLOR_FORMAT_RGB565, "synology_icon")) {
        return false;
    }
    *out = lv_canvas_create(parent);
    if (!*out) {
        canvasBufferFree(buf);
        return false;
    }
    lv_canvas_set_buffer(*out, buf->data, w, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(*out, x, y);
    lv_obj_set_style_border_width(*out, 0, 0);
    lv_obj_set_style_pad_all(*out, 0, 0);
    return true;
}

static void make_label(lv_obj_t* parent, lv_obj_t** out, const char* text, const lv_font_t* font, int x, int y, lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    *out = lv_label_create(parent);
    lv_label_set_text(*out, text);
    lv_obj_set_style_text_font(*out, font, 0);
    lv_obj_set_style_text_color(*out, lv_color_black(), 0);
    lv_obj_set_style_text_align(*out, align, 0);
    lv_obj_set_style_border_width(*out, 0, 0);
    lv_obj_set_style_pad_all(*out, 0, 0);
    lv_obj_set_pos(*out, x, y);
}

bool PageSynology::setup(lv_obj_t* screen) {
    if (!screen) return false;
    if (_setupDone) return s_screen == screen;
    s_screen = screen;

    lv_obj_set_style_bg_color(s_screen, lv_color_white(), 0);
    lv_obj_set_style_text_color(s_screen, lv_color_black(), 0);
    lv_obj_set_style_pad_all(s_screen, 0, 0);
    lv_obj_set_style_border_width(s_screen, 0, 0);

    if (!TopBar::create(s_screen, TopBar::kWeather)) {
        return false;
    }

    // === HEADER CARD (8, 30, 384, 50) ===
    make_card(s_screen, 8, 30, 384, 50, &s_header_card);

    make_canvas(s_header_card, &s_header_icon_canvas, &s_header_icon_buf,
                SYN_NAS_SERVER_WIDTH, SYN_NAS_SERVER_HEIGHT, 8, 13);


    make_label(s_header_card, &s_lbl_title, "群晖监控", &zh_font_16,
               40, 6);
    make_label(s_header_card, &s_lbl_model, "DS920+ DSM 7.2.2", &lv_font_montserrat_12,
               40, 28);

    // Status badge
    s_status_badge = lv_obj_create(s_header_card);
    lv_obj_set_pos(s_status_badge, 300, 4);
    lv_obj_set_size(s_status_badge, 76, 22);
    lv_obj_set_style_bg_color(s_status_badge, lv_color_white(), 0);
    lv_obj_set_style_border_color(s_status_badge, lv_color_black(), 0);
    lv_obj_set_style_border_width(s_status_badge, 1, 0);
    lv_obj_set_style_radius(s_status_badge, 6, 0);
    lv_obj_set_style_pad_all(s_status_badge, 0, 0);
    make_label(s_status_badge, &s_lbl_status, "群晖在线", &zh_font_16, 0, 0, LV_TEXT_ALIGN_CENTER);
    lv_obj_align(s_lbl_status, LV_ALIGN_CENTER, 0, 0);

    make_label(s_header_card, &s_lbl_uptime, "已运行 12天", &zh_font_16,
               0, 28, LV_TEXT_ALIGN_RIGHT);
    lv_obj_set_size(s_lbl_uptime, 376, 18);

    // === CPU TILE (8, 86, 84, 62) ===
    make_card(s_screen, 8, 86, 84, 62, &s_cpu_card);
    make_canvas(s_cpu_card, &s_cpu_icon_canvas, &s_cpu_icon_buf,
                SYN_CPU_WIDTH, SYN_CPU_HEIGHT, 8, 7);
    make_label(s_cpu_card, &s_lbl_cpu_label, "CPU", &lv_font_montserrat_14, 28, 7);
    make_label(s_cpu_card, &s_lbl_cpu_val, "38%", &lv_font_montserrat_20, 8, 31);

    // === MEM TILE (96, 86, 84, 62) ===
    make_card(s_screen, 96, 86, 84, 62, &s_mem_card);
    make_canvas(s_mem_card, &s_mem_icon_canvas, &s_mem_icon_buf,
                SYN_MEMORY_WIDTH, SYN_MEMORY_HEIGHT, 8, 6);
    make_label(s_mem_card, &s_lbl_mem_label, "内存", &zh_font_16, 28, 6);
    make_label(s_mem_card, &s_lbl_mem_val, "67%", &lv_font_montserrat_20, 8, 31);

    // === TEMP TILE (184, 86, 84, 62) ===
    make_card(s_screen, 184, 86, 84, 62, &s_temp_card);
    make_canvas(s_temp_card, &s_temp_icon_canvas, &s_temp_icon_buf,
                SYN_TEMP_WIDTH, SYN_TEMP_HEIGHT, 8, 6);
    make_label(s_temp_card, &s_lbl_temp_label, "温度", &zh_font_16, 28, 6);
    make_label(s_temp_card, &s_lbl_temp_val, "38 C", &lv_font_montserrat_20, 8, 31);
    ui_enable_celsius_marker(s_lbl_temp_val);

    // === NET TILE (272, 86, 120, 62) ===
    make_card(s_screen, 272, 86, 120, 62, &s_net_card);
    make_canvas(s_net_card, &s_net_icon_canvas, &s_net_icon_buf,
                SYN_NETWORK_WIDTH, SYN_NETWORK_HEIGHT, 8, 6);
    make_label(s_net_card, &s_lbl_net_label, "网络", &zh_font_16, 28, 6);
    make_canvas(s_net_card, &s_net_down_canvas, &s_net_down_buf,
                SYN_DOWNLOAD_WIDTH, SYN_DOWNLOAD_HEIGHT, 8, 28);
    make_label(s_net_card, &s_lbl_net_down, "4 KB/s", &lv_font_montserrat_12, 20, 27);
    make_canvas(s_net_card, &s_net_up_canvas, &s_net_up_buf,
                SYN_UPLOAD_WIDTH, SYN_UPLOAD_HEIGHT, 8, 44);
    make_label(s_net_card, &s_lbl_net_up, "2 KB/s", &lv_font_montserrat_12, 20, 43);

    // === STORAGE CARD (8, 154, 384, 90) ===
    make_card(s_screen, 8, 154, 384, 90, &s_storage_card);
    lv_obj_set_hidden(s_storage_card, true);
    make_canvas(s_storage_card, &s_storage_icon_canvas, &s_storage_icon_buf,
                SYN_STORAGE_WIDTH, SYN_STORAGE_HEIGHT, 8, 2);
    make_label(s_storage_card, &s_lbl_storage_title, "存储", &zh_font_16, 28, 2);
    make_label(s_storage_card, &s_lbl_storage_health, "", &zh_font_16,
               8, 2, LV_TEXT_ALIGN_RIGHT);
    lv_obj_set_size(s_lbl_storage_health, 368, 18);

    const int vol_ys[3] = {25, 45, 65};
    for (int i = 0; i < 3; i++) {
        make_label(s_storage_card, &s_vol_label[i], "", &zh_font_16, 8, vol_ys[i]);

        // Progress track
        s_vol_track[i] = lv_obj_create(s_storage_card);
        lv_obj_set_pos(s_vol_track[i], 76, vol_ys[i] + 5);
        lv_obj_set_size(s_vol_track[i], 122, 8);
        lv_obj_set_style_bg_color(s_vol_track[i], lv_color_white(), 0);
        lv_obj_set_style_border_color(s_vol_track[i], lv_color_black(), 0);
        lv_obj_set_style_border_width(s_vol_track[i], 1, 0);
        lv_obj_set_style_radius(s_vol_track[i], 2, 0);
                lv_obj_set_style_pad_all(s_vol_track[i], 0, 0);
            
        // Progress fill inside track
        s_vol_fill[i] = lv_obj_create(s_vol_track[i]);
        lv_obj_set_pos(s_vol_fill[i], 0, 0);
        lv_obj_set_size(s_vol_fill[i], 0, 6);
        lv_obj_set_style_bg_color(s_vol_fill[i], lv_color_black(), 0);
        lv_obj_set_style_border_width(s_vol_fill[i], 0, 0);
        lv_obj_set_style_radius(s_vol_fill[i], 1, 0);
        lv_obj_set_style_pad_all(s_vol_fill[i], 0, 0);

        make_label(s_storage_card, &s_vol_pct[i], "", &lv_font_montserrat_14,
                   206, vol_ys[i] + 1, LV_TEXT_ALIGN_RIGHT);
        make_label(s_storage_card, &s_vol_cap[i], "", &lv_font_montserrat_12,
                   252, vol_ys[i] + 2, LV_TEXT_ALIGN_RIGHT);
        make_label(s_storage_card, &s_vol_temp[i], "", &lv_font_montserrat_14,
                   334, vol_ys[i] + 1, LV_TEXT_ALIGN_RIGHT);
        ui_enable_celsius_marker(s_vol_temp[i]);
        lv_obj_set_hidden(s_vol_label[i], true);
        lv_obj_set_hidden(s_vol_track[i], true);
        lv_obj_set_hidden(s_vol_fill[i], true);
        lv_obj_set_hidden(s_vol_pct[i], true);
        lv_obj_set_hidden(s_vol_cap[i], true);
        lv_obj_set_hidden(s_vol_temp[i], true);
    }

    // === DOCKER CARD (8, 250, 384, 44) ===
    make_card(s_screen, 8, 250, 384, 44, &s_docker_card);
    make_canvas(s_docker_card, &s_docker_icon_canvas, &s_docker_icon_buf,
                SYN_DOCKER_WIDTH, SYN_DOCKER_HEIGHT, 8, 2);
    make_label(s_docker_card, &s_lbl_docker_title, "容器", &zh_font_16, 34, 6);

    // Run badge
    s_lbl_run = lv_obj_create(s_docker_card);
    lv_obj_set_pos(s_lbl_run, 92, 4);
    lv_obj_set_size(s_lbl_run, 92, 34);
    lv_obj_set_style_bg_color(s_lbl_run, lv_color_white(), 0);
    lv_obj_set_style_border_color(s_lbl_run, lv_color_black(), 0);
    lv_obj_set_style_border_width(s_lbl_run, 1, 0);
    lv_obj_set_style_radius(s_lbl_run, 6, 0);
    lv_obj_set_style_pad_all(s_lbl_run, 0, 0);
    lv_obj_t* run_lbl_inner = lv_label_create(s_lbl_run);
    lv_label_set_text(run_lbl_inner, "运行 5");
    lv_obj_set_style_text_font(run_lbl_inner, &zh_font_16, 0);
    lv_obj_set_style_text_color(run_lbl_inner, lv_color_black(), 0);
    lv_obj_align(run_lbl_inner, LV_ALIGN_CENTER, 0, 0);

    // Stop badge
    s_lbl_stop = lv_obj_create(s_docker_card);
    lv_obj_set_pos(s_lbl_stop, 190, 4);
    lv_obj_set_size(s_lbl_stop, 92, 34);
    lv_obj_set_style_bg_color(s_lbl_stop, lv_color_white(), 0);
    lv_obj_set_style_border_color(s_lbl_stop, lv_color_black(), 0);
    lv_obj_set_style_border_width(s_lbl_stop, 1, 0);
    lv_obj_set_style_radius(s_lbl_stop, 6, 0);
    lv_obj_set_style_pad_all(s_lbl_stop, 0, 0);
    lv_obj_t* stop_lbl_inner = lv_label_create(s_lbl_stop);
    lv_label_set_text(stop_lbl_inner, "停止 2");
    lv_obj_set_style_text_font(stop_lbl_inner, &zh_font_16, 0);
    lv_obj_set_style_text_color(stop_lbl_inner, lv_color_black(), 0);
    lv_obj_align(stop_lbl_inner, LV_ALIGN_CENTER, 0, 0);

    // Error badge
    s_lbl_err = lv_obj_create(s_docker_card);
    lv_obj_set_pos(s_lbl_err, 288, 4);
    lv_obj_set_size(s_lbl_err, 92, 34);
    lv_obj_set_style_bg_color(s_lbl_err, lv_color_white(), 0);
    lv_obj_set_style_border_color(s_lbl_err, lv_color_black(), 0);
    lv_obj_set_style_border_width(s_lbl_err, 1, 0);
    lv_obj_set_style_radius(s_lbl_err, 6, 0);
    lv_obj_set_style_pad_all(s_lbl_err, 0, 0);
    lv_obj_t* err_lbl_inner = lv_label_create(s_lbl_err);
    lv_label_set_text(err_lbl_inner, "异常 1");
    lv_obj_set_style_text_font(err_lbl_inner, &zh_font_16, 0);
    lv_obj_set_style_text_color(err_lbl_inner, lv_color_black(), 0);
    lv_obj_align(err_lbl_inner, LV_ALIGN_CENTER, 0, 0);

    if (!s_header_icon_buf.valid() || !s_cpu_icon_buf.valid() ||
        !s_mem_icon_buf.valid() || !s_temp_icon_buf.valid() ||
        !s_net_icon_buf.valid() || !s_net_down_buf.valid() ||
        !s_net_up_buf.valid() || !s_storage_icon_buf.valid() ||
        !s_docker_icon_buf.valid()) {
        Serial.println("[Synology] icon canvas allocation failed, rollback");
        return false;
    }

    _setupDone = true;
    return true;
}

void PageSynology::teardown(lv_obj_t* screen) {
    if (!screen || screen != s_screen) return;
    canvasBufferRelease(&s_header_icon_canvas, &s_header_icon_buf);
    canvasBufferRelease(&s_cpu_icon_canvas, &s_cpu_icon_buf);
    canvasBufferRelease(&s_mem_icon_canvas, &s_mem_icon_buf);
    canvasBufferRelease(&s_temp_icon_canvas, &s_temp_icon_buf);
    canvasBufferRelease(&s_net_icon_canvas, &s_net_icon_buf);
    canvasBufferRelease(&s_net_down_canvas, &s_net_down_buf);
    canvasBufferRelease(&s_net_up_canvas, &s_net_up_buf);
    canvasBufferRelease(&s_storage_icon_canvas, &s_storage_icon_buf);
    canvasBufferRelease(&s_docker_icon_canvas, &s_docker_icon_buf);
    TopBar::destroy(screen);
    s_screen = nullptr;
    _setupDone = false;
    s_header_card = nullptr;
    s_lbl_title = nullptr;
    s_lbl_model = nullptr;
    s_lbl_uptime = nullptr;
    s_status_badge = nullptr;
    s_lbl_status = nullptr;
    s_cpu_card = nullptr;
    s_lbl_cpu_label = nullptr;
    s_lbl_cpu_val = nullptr;
    s_mem_card = nullptr;
    s_lbl_mem_label = nullptr;
    s_lbl_mem_val = nullptr;
    s_temp_card = nullptr;
    s_lbl_temp_label = nullptr;
    s_lbl_temp_val = nullptr;
    s_net_card = nullptr;
    s_lbl_net_label = nullptr;
    s_lbl_net_down = nullptr;
    s_lbl_net_up = nullptr;
    s_storage_card = nullptr;
    s_lbl_storage_title = nullptr;
    s_lbl_storage_health = nullptr;
    for (int i = 0; i < 3; i++) {
        s_vol_label[i] = nullptr;
        s_vol_track[i] = nullptr;
        s_vol_fill[i] = nullptr;
        s_vol_pct[i] = nullptr;
        s_vol_cap[i] = nullptr;
        s_vol_temp[i] = nullptr;
    }
    s_docker_card = nullptr;
    s_lbl_docker_title = nullptr;
    s_lbl_run = nullptr;
    s_lbl_stop = nullptr;
    s_lbl_err = nullptr;
}

void PageSynology::render(const DataContext& ctx) {
    if (!s_screen) return;
    TopBar::update(ctx);

    if (s_header_icon_canvas) {
        lv_canvas_fill_bg(s_header_icon_canvas, lv_color_white(), LV_OPA_COVER);
        draw_bitmap(s_header_icon_canvas, syn_nas_server_bits,
                    SYN_NAS_SERVER_WIDTH, SYN_NAS_SERVER_HEIGHT,
                    SYN_NAS_SERVER_BYTES_PER_ROW, 0, 0);
        lv_obj_invalidate(s_header_icon_canvas);
    }
if (s_cpu_icon_canvas) {
        lv_canvas_fill_bg(s_cpu_icon_canvas, lv_color_white(), LV_OPA_COVER);
        draw_bitmap(s_cpu_icon_canvas, syn_cpu_bits,
                    SYN_CPU_WIDTH, SYN_CPU_HEIGHT, SYN_CPU_BYTES_PER_ROW, 0, 0);
        lv_obj_invalidate(s_cpu_icon_canvas);
    }
    if (s_mem_icon_canvas) {
        lv_canvas_fill_bg(s_mem_icon_canvas, lv_color_white(), LV_OPA_COVER);
        draw_bitmap(s_mem_icon_canvas, syn_memory_bits,
                    SYN_MEMORY_WIDTH, SYN_MEMORY_HEIGHT, SYN_MEMORY_BYTES_PER_ROW, 0, 0);
        lv_obj_invalidate(s_mem_icon_canvas);
    }
    if (s_temp_icon_canvas) {
        lv_canvas_fill_bg(s_temp_icon_canvas, lv_color_white(), LV_OPA_COVER);
        draw_bitmap(s_temp_icon_canvas, syn_temp_bits,
                    SYN_TEMP_WIDTH, SYN_TEMP_HEIGHT, SYN_TEMP_BYTES_PER_ROW, 0, 0);
        lv_obj_invalidate(s_temp_icon_canvas);
    }
    if (s_net_icon_canvas) {
        lv_canvas_fill_bg(s_net_icon_canvas, lv_color_white(), LV_OPA_COVER);
        draw_bitmap(s_net_icon_canvas, syn_network_bits,
                    SYN_NETWORK_WIDTH, SYN_NETWORK_HEIGHT, SYN_NETWORK_BYTES_PER_ROW, 0, 0);
        lv_obj_invalidate(s_net_icon_canvas);
    }
    if (s_net_down_canvas) {
        lv_canvas_fill_bg(s_net_down_canvas, lv_color_white(), LV_OPA_COVER);
        draw_bitmap(s_net_down_canvas, syn_download_bits,
                    SYN_DOWNLOAD_WIDTH, SYN_DOWNLOAD_HEIGHT, SYN_DOWNLOAD_BYTES_PER_ROW, 0, 0);
        lv_obj_invalidate(s_net_down_canvas);
    }
    if (s_net_up_canvas) {
        lv_canvas_fill_bg(s_net_up_canvas, lv_color_white(), LV_OPA_COVER);
        draw_bitmap(s_net_up_canvas, syn_upload_bits,
                    SYN_UPLOAD_WIDTH, SYN_UPLOAD_HEIGHT, SYN_UPLOAD_BYTES_PER_ROW, 0, 0);
        lv_obj_invalidate(s_net_up_canvas);
    }
    if (s_storage_icon_canvas) {
        lv_canvas_fill_bg(s_storage_icon_canvas, lv_color_white(), LV_OPA_COVER);
        draw_bitmap(s_storage_icon_canvas, syn_storage_bits,
                    SYN_STORAGE_WIDTH, SYN_STORAGE_HEIGHT, SYN_STORAGE_BYTES_PER_ROW, 0, 0);
        lv_obj_invalidate(s_storage_icon_canvas);
    }
    if (s_docker_icon_canvas) {
        lv_canvas_fill_bg(s_docker_icon_canvas, lv_color_white(), LV_OPA_COVER);
        draw_bitmap(s_docker_icon_canvas, syn_docker_bits,
                    SYN_DOCKER_WIDTH, SYN_DOCKER_HEIGHT, SYN_DOCKER_BYTES_PER_ROW, 0, 0);
        lv_obj_invalidate(s_docker_icon_canvas);
    }

    const auto& nas = ctx.nas;

    // === Header ===
    if (nas.valid) {
        char model_line[96];
        char dsm_ver[32] = "";
        const char *fw = nas.firmware;
        const char *dsm_p = strstr(fw, "DSM");
        if (dsm_p) {
            const char *dash = strchr(dsm_p, '-');
            const char *up = strstr(dsm_p, "Update ");
            int ver_len;
            if (dash) ver_len = (int)(dash - dsm_p);
            else if (up) ver_len = (int)(up - dsm_p);
            else ver_len = (int)strlen(dsm_p);
            strlcpy(dsm_ver, dsm_p,
                    ver_len + 1 < (int)sizeof(dsm_ver) ? ver_len + 1 : (int)sizeof(dsm_ver));
            if (up) {
                char up_num[12];
                snprintf(up_num, sizeof(up_num), "Up%s", up + 7);
                strlcat(dsm_ver, " ", sizeof(dsm_ver));
                strlcat(dsm_ver, up_num, sizeof(dsm_ver));
            }
        }
        snprintf(model_line, sizeof(model_line), "%s %s",
                 strlen(nas.model) > 0 ? nas.model : "---",
                 strlen(dsm_ver) > 0 ? dsm_ver : "DSM");
        lv_label_set_text(s_lbl_model, model_line);

        uint32_t days = nas.upTimeSec / 86400;
        uint32_t hours = (nas.upTimeSec % 86400) / 3600;
        char uptime[32];
        if (days > 0) snprintf(uptime, sizeof(uptime), "已运行 %u天%u小时", days, hours);
        else snprintf(uptime, sizeof(uptime), "已运行 %u小时", hours);
        lv_label_set_text(s_lbl_uptime, uptime);

        lv_label_set_text(s_lbl_status, "群晖在线");
        lv_obj_set_style_border_color(s_status_badge, lv_color_black(), 0);
    } else {
        lv_label_set_text(s_lbl_model, "---");
        lv_label_set_text(s_lbl_uptime, "");
        lv_label_set_text(s_lbl_status, "群晖离线");
    }

    // === CPU ===
    if (nas.valid) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%.0f%%", nas.cpuUsage);
        lv_label_set_text(s_lbl_cpu_val, buf);
    } else {
        lv_label_set_text(s_lbl_cpu_val, "--");
    }

    // === MEM ===
    if (nas.valid) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%.0f%%", nas.memUsage);
        lv_label_set_text(s_lbl_mem_val, buf);
    } else {
        lv_label_set_text(s_lbl_mem_val, "--");
    }

    // === TEMP ===
    if (nas.valid && nas.sysTemp >= 0) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d C", nas.sysTemp);
        lv_label_set_text(s_lbl_temp_val, buf);
    } else {
        lv_label_set_text(s_lbl_temp_val, "--");
    }

    // === NET ===
    if (nas.valid) {
        char down_buf[20], up_buf[20];
        float rx_mb = nas.netRxBps / (1024.0f * 1024.0f);
        float tx_mb = nas.netTxBps / (1024.0f * 1024.0f);
        if (rx_mb >= 0.1f) snprintf(down_buf, sizeof(down_buf), "%.1f MB/s", rx_mb);
        else snprintf(down_buf, sizeof(down_buf), "%.0f KB/s", nas.netRxBps / 1024.0f);
        if (tx_mb >= 0.1f) snprintf(up_buf, sizeof(up_buf), "%.1f MB/s", tx_mb);
        else snprintf(up_buf, sizeof(up_buf), "%.0f KB/s", nas.netTxBps / 1024.0f);
        lv_label_set_text(s_lbl_net_down, down_buf);
        lv_label_set_text(s_lbl_net_up, up_buf);
    } else {
        lv_label_set_text(s_lbl_net_down, "--");
        lv_label_set_text(s_lbl_net_up, "--");
    }

    // === Storage ===
    if (!nas.valid || nas.diskCount <= 0) {
        lv_obj_set_hidden(s_storage_card, true);
        lv_label_set_text(s_lbl_storage_health, "");
        for (int i = 0; i < 3; i++) {
            lv_obj_set_hidden(s_vol_label[i], true);
            lv_obj_set_hidden(s_vol_track[i], true);
            lv_obj_set_hidden(s_vol_fill[i], true);
            lv_obj_set_hidden(s_vol_pct[i], true);
            lv_obj_set_hidden(s_vol_cap[i], true);
            lv_obj_set_hidden(s_vol_temp[i], true);
        }
    } else {
        int normal = 0;
        lv_obj_set_hidden(s_storage_card, false);
        lv_obj_update_layout(s_storage_card);
        for (int i = 0; i < nas.diskCount; i++) {
            if (strcmp(nas.disks[i].status, "normal") == 0 &&
                strcmp(nas.disks[i].smart, "normal") == 0) normal++;
        }
        char health[48];
        if (normal == nas.diskCount) {
            snprintf(health, sizeof(health), "磁盘 正常");
        } else {
            char bad_nums[24] = "";
            int first_bad = 1;
            for (int i = 0; i < nas.diskCount; i++) {
                bool is_bad = (strcmp(nas.disks[i].status, "normal") != 0 ||
                              strcmp(nas.disks[i].smart, "normal") != 0);
                if (is_bad) {
                    char disk_id[8];
                    const char *name = nas.disks[i].name;
                    const char *p = strchr(name, ' ');
                    if (p) name = p + 1;
                    snprintf(disk_id, sizeof(disk_id), "%s%d",
                             first_bad ? "" : ",", i + 1);
                    strncat(bad_nums, disk_id, sizeof(bad_nums) - strlen(bad_nums) - 1);
                    first_bad = 0;
                }
            }
            snprintf(health, sizeof(health), "磁盘%s 异常", bad_nums);
        }
        lv_label_set_text(s_lbl_storage_health, health);

        int rows = nas.diskCount < 3 ? nas.diskCount : 3;
        for (int i = 0; i < 3; i++) {
            if (i < rows) {
                const auto& disk = nas.disks[i];
                const auto& vol = i < nas.volCount ? nas.volumes[i] : DataContext::NasVol{};

                char label[32];
                const char *name = disk.name;
                const char *p = strchr(name, ' ');
                if (p) name = p + 1;
                snprintf(label, sizeof(label), "硬盘%s", name);
                lv_label_set_text(s_vol_label[i], label);

                int pct = (int)vol.usedPct;
                int bar_w = (pct * 122) / 100;
                if (bar_w < 0) bar_w = 0;
                if (bar_w > 122) bar_w = 122;
                lv_obj_set_size(s_vol_fill[i], bar_w, 6);

                char pct_buf[8];
                snprintf(pct_buf, sizeof(pct_buf), "%d%%", pct);
                lv_label_set_text(s_vol_pct[i], pct_buf);

                char cap_buf[24];
                float used_disp = vol.usedGB;
                float total_disp = vol.totalGB;
                const char *unit = "GB";
                if (total_disp >= 1024.0f) {
                    used_disp /= 1024.0f;
                    total_disp /= 1024.0f;
                    unit = "TB";
                }
                snprintf(cap_buf, sizeof(cap_buf), "%.1f/%.1f%s", used_disp, total_disp, unit);
                lv_label_set_text(s_vol_cap[i], cap_buf);

                char temp_buf[16];
                if (disk.temp >= 0) snprintf(temp_buf, sizeof(temp_buf), "%d C", disk.temp);
                else snprintf(temp_buf, sizeof(temp_buf), "? C");
                lv_label_set_text(s_vol_temp[i], temp_buf);

                lv_obj_set_hidden(s_vol_label[i], false);
                lv_obj_set_hidden(s_vol_track[i], false);
                lv_obj_set_hidden(s_vol_fill[i], false);
                lv_obj_set_hidden(s_vol_pct[i], false);
                lv_obj_set_hidden(s_vol_cap[i], false);
                lv_obj_set_hidden(s_vol_temp[i], false);
            } else {
                lv_obj_set_hidden(s_vol_label[i], true);
                lv_obj_set_hidden(s_vol_track[i], true);
                lv_obj_set_hidden(s_vol_fill[i], true);
                lv_obj_set_hidden(s_vol_pct[i], true);
                lv_obj_set_hidden(s_vol_cap[i], true);
                lv_obj_set_hidden(s_vol_temp[i], true);
            }
        }
    }
    // === Docker badges ===
    if (nas.dockerValid) {
        char run_buf[16], stop_buf[16], err_buf[16];
        snprintf(run_buf, sizeof(run_buf), "运行 %d", nas.dockerRunning);
        snprintf(stop_buf, sizeof(stop_buf), "停止 %d", nas.dockerStopped + nas.dockerCreated);
        snprintf(err_buf, sizeof(err_buf), "异常 %d", nas.dockerError);

        lv_obj_t* run_inner = lv_obj_get_child(s_lbl_run, 0);
        lv_obj_t* stop_inner = lv_obj_get_child(s_lbl_stop, 0);
        lv_obj_t* err_inner = lv_obj_get_child(s_lbl_err, 0);
        if (run_inner) lv_label_set_text((lv_obj_t*)run_inner, run_buf);
        if (stop_inner) lv_label_set_text((lv_obj_t*)stop_inner, stop_buf);
        if (err_inner) lv_label_set_text((lv_obj_t*)err_inner, err_buf);
    } else {
        lv_obj_t* run_inner = lv_obj_get_child(s_lbl_run, 0);
        lv_obj_t* stop_inner = lv_obj_get_child(s_lbl_stop, 0);
        lv_obj_t* err_inner = lv_obj_get_child(s_lbl_err, 0);
        const char *na = "N/A";
        if (run_inner) lv_label_set_text((lv_obj_t*)run_inner, na);
        if (stop_inner) lv_label_set_text((lv_obj_t*)stop_inner, na);
        if (err_inner) lv_label_set_text((lv_obj_t*)err_inner, na);
    }
}
