#include "casio_clock.h"

#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "casio";

/* 7-segment bit masks: A B C D E F G */
static const uint8_t SEG[10] = {
    0x3F, /* 0 ABCDEF  */
    0x06, /* 1 BC      */
    0x5B, /* 2 ABDEG   */
    0x4F, /* 3 ABCDG   */
    0x66, /* 4 BCFG    */
    0x6D, /* 5 ACDFG   */
    0x7D, /* 6 ACDEFG  */
    0x07, /* 7 ABC     */
    0x7F, /* 8 ABCDEFG */
    0x6F, /* 9 ABCDFG  */
};

static void *spiram_or_internal(size_t bytes)
{
    void *p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) {
        p = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    return p;
}

esp_err_t casio_clock_create(casio_clock_t *c, lv_obj_t *parent, uint16_t w, uint16_t h)
{
    memset(c, 0, sizeof(*c));
    c->width = w;
    c->height = h;

    size_t buf_size = LV_CANVAS_BUF_SIZE(w, h, 16, LV_DRAW_BUF_STRIDE_ALIGN);
    c->buf = spiram_or_internal(buf_size);
    if (!c->buf) {
        ESP_LOGE(TAG, "alloc failed");
        return ESP_ERR_NO_MEM;
    }

    c->canvas = lv_canvas_create(parent);
    if (!c->canvas) {
        heap_caps_free(c->buf);
        c->buf = NULL;
        return ESP_FAIL;
    }
    lv_canvas_set_buffer(c->canvas, c->buf, w, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_remove_flag(c->canvas, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(c->canvas, LV_OBJ_FLAG_HIDDEN);

    casio_clock_reset(c);
    return ESP_OK;
}

void casio_clock_destroy(casio_clock_t *c)
{
    if (!c) {
        return;
    }
    if (c->canvas) {
        lv_obj_delete(c->canvas);
        c->canvas = NULL;
    }
    if (c->buf) {
        heap_caps_free(c->buf);
        c->buf = NULL;
    }
}

void casio_clock_reset(casio_clock_t *c)
{
    c->wall_anchor_us = esp_timer_get_time();
    c->wall_sec_at_anchor = 12 * 3600; /* default noon */

    struct timeval tv;
    if (gettimeofday(&tv, NULL) == 0) {
        struct tm tm_info;
        if (localtime_r(&tv.tv_sec, &tm_info) && tm_info.tm_year + 1900 >= 2020) {
            c->wall_sec_at_anchor = tm_info.tm_hour * 3600 + tm_info.tm_min * 60 + tm_info.tm_sec;
        }
    }

    c->sw_running = false;
    c->sw_accum_us = 0;
    c->sw_start_us = 0;
    c->touch_was_down = false;
}

void casio_clock_toggle_stopwatch(casio_clock_t *c)
{
    int64_t now = esp_timer_get_time();
    if (c->sw_running) {
        c->sw_accum_us += now - c->sw_start_us;
        c->sw_running = false;
    } else {
        c->sw_start_us = now;
        c->sw_running = true;
    }
}

void casio_clock_reset_stopwatch(casio_clock_t *c)
{
    c->sw_running = false;
    c->sw_accum_us = 0;
    c->sw_start_us = 0;
}

void casio_clock_update(casio_clock_t *c, bool touch_down, float dt_s)
{
    (void)dt_s;
    /* Tap screen: reset stopwatch when stopped. */
    if (touch_down && !c->touch_was_down) {
        if (!c->sw_running) {
            casio_clock_reset_stopwatch(c);
        }
    }
    c->touch_was_down = touch_down;
}

static void fill_rect(lv_layer_t *layer, int x, int y, int w, int h, uint32_t color)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = lv_color_hex(color);
    rect.bg_opa = LV_OPA_COVER;
    rect.border_width = 0;
    rect.radius = 0;
    lv_area_t a = {x, y, x + w - 1, y + h - 1};
    lv_draw_rect(layer, &rect, &a);
}

static void draw_label(lv_layer_t *layer, const char *txt, int x, int y, int w, int h, uint32_t color)
{
    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.color = lv_color_hex(color);
    dsc.font = &lv_font_montserrat_14;
    dsc.text = txt;
    dsc.opa = LV_OPA_COVER;
    lv_area_t area = {x, y, x + w, y + h};
    lv_draw_label(layer, &dsc, &area);
}

static void draw_seg_digit(lv_layer_t *layer, int x, int y, int dw, int dh, int digit, uint32_t on, uint32_t off)
{
    uint8_t m = (digit >= 0 && digit <= 9) ? SEG[digit] : 0;
    int t = (dh < 28) ? 3 : 5; /* thickness */
    int gap = 1;
    int mid = y + dh / 2;

    /* A top */
    fill_rect(layer, x + t, y, dw - 2 * t, t, (m & 0x01) ? on : off);
    /* F upper-left */
    fill_rect(layer, x, y + t + gap, t, mid - y - t - gap * 2, (m & 0x20) ? on : off);
    /* B upper-right */
    fill_rect(layer, x + dw - t, y + t + gap, t, mid - y - t - gap * 2, (m & 0x02) ? on : off);
    /* G middle */
    fill_rect(layer, x + t, mid - t / 2, dw - 2 * t, t, (m & 0x40) ? on : off);
    /* E lower-left */
    fill_rect(layer, x, mid + gap, t, y + dh - t - (mid + gap), (m & 0x10) ? on : off);
    /* C lower-right */
    fill_rect(layer, x + dw - t, mid + gap, t, y + dh - t - (mid + gap), (m & 0x04) ? on : off);
    /* D bottom */
    fill_rect(layer, x + t, y + dh - t, dw - 2 * t, t, (m & 0x08) ? on : off);
}

static void draw_colon(lv_layer_t *layer, int x, int y, int dh, bool on, uint32_t color, uint32_t dim)
{
    int s = (dh < 28) ? 4 : 6;
    uint32_t c = on ? color : dim;
    fill_rect(layer, x, y + dh / 3 - s / 2, s, s, c);
    fill_rect(layer, x, y + 2 * dh / 3 - s / 2, s, s, c);
}

static void draw_hhmmss(lv_layer_t *layer, int x, int y, int dw, int dh, int gap, int colon_w,
                        int h, int m, int s, bool blink_on, uint32_t on, uint32_t off)
{
    int cx = x;
    draw_seg_digit(layer, cx, y, dw, dh, h / 10, on, off);
    cx += dw + gap;
    draw_seg_digit(layer, cx, y, dw, dh, h % 10, on, off);
    cx += dw + gap;
    draw_colon(layer, cx, y, dh, blink_on, on, off);
    cx += colon_w;
    draw_seg_digit(layer, cx, y, dw, dh, m / 10, on, off);
    cx += dw + gap;
    draw_seg_digit(layer, cx, y, dw, dh, m % 10, on, off);
    cx += dw + gap;
    draw_colon(layer, cx, y, dh, blink_on, on, off);
    cx += colon_w;
    draw_seg_digit(layer, cx, y, dw, dh, s / 10, on, off);
    cx += dw + gap;
    draw_seg_digit(layer, cx, y, dw, dh, s % 10, on, off);
}

static int64_t stopwatch_us(const casio_clock_t *c)
{
    int64_t us = c->sw_accum_us;
    if (c->sw_running) {
        us += esp_timer_get_time() - c->sw_start_us;
    }
    return us;
}

void casio_clock_draw(casio_clock_t *c)
{
    if (!c || !c->canvas) {
        return;
    }

    int64_t now = esp_timer_get_time();
    int64_t elapsed_s = (now - c->wall_anchor_us) / 1000000LL;
    int wall = c->wall_sec_at_anchor + (int)elapsed_s;
    wall %= 86400;
    if (wall < 0) {
        wall += 86400;
    }
    int hh = wall / 3600;
    int mm = (wall / 60) % 60;
    int ss = wall % 60;
    bool blink = ((now / 500000LL) % 2) == 0;

    int64_t sw = stopwatch_us(c);
    if (sw < 0) {
        sw = 0;
    }
    int sw_cs = (int)((sw / 10000LL) % 100); /* centiseconds */
    int sw_total_s = (int)(sw / 1000000LL);
    int sw_h = (sw_total_s / 3600) % 100;
    int sw_m = (sw_total_s / 60) % 60;
    int sw_s = sw_total_s % 60;

    const uint32_t case_c = 0x2C3038;
    const uint32_t bezel = 0x8A9098;
    const uint32_t lcd_bg = 0xC5D4A1;
    const uint32_t digit_on = 0x1A2210;
    const uint32_t digit_off = 0xB4C290;
    const uint32_t accent = 0xD0D5DA;

    lv_canvas_fill_bg(c->canvas, lv_color_hex(0x14181E), LV_OPA_COVER);
    lv_layer_t layer;
    lv_canvas_init_layer(c->canvas, &layer);

    int margin = 18;
    int case_x = margin;
    int case_y = 36;
    int case_w = c->width - 2 * margin;
    int case_h = c->height - 72;

    fill_rect(&layer, case_x, case_y, case_w, case_h, case_c);
    fill_rect(&layer, case_x + 8, case_y + 8, case_w - 16, case_h - 16, bezel);

    int lcd_x = case_x + 22;
    int lcd_y = case_y + 50;
    int lcd_w = case_w - 44;
    int lcd_h = case_h - 100;
    fill_rect(&layer, lcd_x, lcd_y, lcd_w, lcd_h, lcd_bg);

    /* Branding */
    draw_label(&layer, "CASIO", lcd_x + 12, case_y + 18, 80, 20, accent);
    draw_label(&layer, "QUARTZ", lcd_x + lcd_w - 90, case_y + 18, 80, 20, accent);
    draw_label(&layer, "WR", lcd_x + lcd_w / 2 - 12, case_y + 18, 40, 20, 0x6A7080);

    /* Mode row */
    draw_label(&layer, c->sw_running ? "ST  RUN" : "ST  STP", lcd_x + 14, lcd_y + 10, 120, 18, digit_on);
    draw_label(&layer, "24H", lcd_x + lcd_w - 50, lcd_y + 10, 40, 18, digit_on);

    /* Main time HH:MM:SS */
    int dw = 34;
    int dh = 58;
    int gap = 6;
    int colon_w = 14;
    int row_w = 6 * dw + 4 * gap + 2 * colon_w;
    int tx = lcd_x + (lcd_w - row_w) / 2;
    int ty = lcd_y + 42;
    draw_hhmmss(&layer, tx, ty, dw, dh, gap, colon_w, hh, mm, ss, blink, digit_on, digit_off);

    /* Divider */
    fill_rect(&layer, lcd_x + 16, ty + dh + 18, lcd_w - 32, 2, digit_off);

    /* Stopwatch line: H:MM:SS:CC (or MM:SS:CC if under 1h) */
    int sdw = 22;
    int sdh = 36;
    int sgap = 4;
    int scol = 10;
    int sty = ty + dh + 36;
    draw_label(&layer, "STW", lcd_x + 14, sty - 4, 40, 16, digit_on);

    int sx = lcd_x + 56;
    if (sw_h > 0) {
        draw_seg_digit(&layer, sx, sty, sdw, sdh, sw_h / 10, digit_on, digit_off);
        sx += sdw + sgap;
        draw_seg_digit(&layer, sx, sty, sdw, sdh, sw_h % 10, digit_on, digit_off);
        sx += sdw + sgap;
        draw_colon(&layer, sx, sty, sdh, true, digit_on, digit_off);
        sx += scol;
    }
    draw_seg_digit(&layer, sx, sty, sdw, sdh, sw_m / 10, digit_on, digit_off);
    sx += sdw + sgap;
    draw_seg_digit(&layer, sx, sty, sdw, sdh, sw_m % 10, digit_on, digit_off);
    sx += sdw + sgap;
    draw_colon(&layer, sx, sty, sdh, true, digit_on, digit_off);
    sx += scol;
    draw_seg_digit(&layer, sx, sty, sdw, sdh, sw_s / 10, digit_on, digit_off);
    sx += sdw + sgap;
    draw_seg_digit(&layer, sx, sty, sdw, sdh, sw_s % 10, digit_on, digit_off);
    sx += sdw + sgap;
    /* centiseconds separator as small bar */
    fill_rect(&layer, sx, sty + sdh - 8, 4, 4, digit_on);
    sx += 8;
    draw_seg_digit(&layer, sx, sty, sdw, sdh, sw_cs / 10, digit_on, digit_off);
    sx += sdw + sgap;
    draw_seg_digit(&layer, sx, sty, sdw, sdh, sw_cs % 10, digit_on, digit_off);

    draw_label(&layer, "click: start/stop   tap: reset", case_x + 16, case_y + case_h - 28, case_w - 32, 18, 0xA0A8B0);

    lv_canvas_finish_layer(c->canvas, &layer);
}
