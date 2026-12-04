#include "draw_board.h"

#include <math.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"

static const char *TAG = "draw";

static void *spiram_or_internal(size_t bytes)
{
    void *p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) {
        p = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    return p;
}

static int paint_h(const draw_board_t *d)
{
    return (int)d->height - DRAW_TOOLBAR_H;
}

static void clear_paint(draw_board_t *d)
{
    if (d->rgb) {
        memset(d->rgb, 0, (size_t)d->width * (size_t)d->height * 3);
    }
    d->dirty = true;
}

esp_err_t draw_board_create(draw_board_t *d, lv_obj_t *parent, uint16_t w, uint16_t h)
{
    memset(d, 0, sizeof(*d));
    d->width = w;
    d->height = h;
    d->color = DRAW_COLOR_RED;

    size_t buf_size = LV_CANVAS_BUF_SIZE(w, h, 16, LV_DRAW_BUF_STRIDE_ALIGN);
    d->buf = spiram_or_internal(buf_size);
    d->rgb = spiram_or_internal((size_t)w * (size_t)h * 3);
    if (!d->buf || !d->rgb) {
        draw_board_destroy(d);
        ESP_LOGE(TAG, "alloc failed");
        return ESP_ERR_NO_MEM;
    }

    d->canvas = lv_canvas_create(parent);
    if (!d->canvas) {
        draw_board_destroy(d);
        return ESP_FAIL;
    }
    lv_canvas_set_buffer(d->canvas, d->buf, w, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_remove_flag(d->canvas, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(d->canvas, LV_OBJ_FLAG_HIDDEN);

    draw_board_reset(d);
    return ESP_OK;
}

void draw_board_destroy(draw_board_t *d)
{
    if (!d) {
        return;
    }
    if (d->canvas) {
        lv_obj_delete(d->canvas);
        d->canvas = NULL;
    }
    if (d->rgb) {
        heap_caps_free(d->rgb);
        d->rgb = NULL;
    }
    if (d->buf) {
        heap_caps_free(d->buf);
        d->buf = NULL;
    }
}

void draw_board_reset(draw_board_t *d)
{
    d->color = DRAW_COLOR_RED;
    d->touch_was_down = false;
    clear_paint(d);
}

static void add_pixel(draw_board_t *d, int x, int y, uint8_t add_r, uint8_t add_g, uint8_t add_b)
{
    if ((unsigned)x >= d->width || (unsigned)y >= (unsigned)paint_h(d)) {
        return;
    }
    size_t i = ((size_t)y * d->width + (size_t)x) * 3;
    uint16_t r = d->rgb[i] + add_r;
    uint16_t g = d->rgb[i + 1] + add_g;
    uint16_t b = d->rgb[i + 2] + add_b;
    d->rgb[i] = (r > 255) ? 255 : (uint8_t)r;
    d->rgb[i + 1] = (g > 255) ? 255 : (uint8_t)g;
    d->rgb[i + 2] = (b > 255) ? 255 : (uint8_t)b;
}

static void stamp_circle(draw_board_t *d, float cx, float cy)
{
    uint8_t ar = 0, ag = 0, ab = 0;
    if (d->color == DRAW_COLOR_RED) {
        ar = 255;
    } else if (d->color == DRAW_COLOR_GREEN) {
        ag = 255;
    } else {
        ab = 255;
    }

    int r = DRAW_BRUSH_R;
    int r2 = r * r;
    int x0 = (int)cx;
    int y0 = (int)cy;
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r2) {
                add_pixel(d, x0 + dx, y0 + dy, ar, ag, ab);
            }
        }
    }
    d->dirty = true;
}

static void stroke_to(draw_board_t *d, float x, float y)
{
    float dx = x - d->last_x;
    float dy = y - d->last_y;
    float dist = sqrtf(dx * dx + dy * dy);
    int steps = (int)(dist / 2.0f) + 1;
    for (int i = 1; i <= steps; i++) {
        float t = (float)i / (float)steps;
        stamp_circle(d, d->last_x + dx * t, d->last_y + dy * t);
    }
    d->last_x = x;
    d->last_y = y;
}

static int hit_button(const draw_board_t *d, float x, float y)
{
    int ph = paint_h(d);
    if (y < (float)ph) {
        return -1;
    }
    /* 4 equal buttons: R G B Clean */
    float bw = (float)d->width / 4.0f;
    int idx = (int)(x / bw);
    if (idx < 0) {
        idx = 0;
    }
    if (idx > 3) {
        idx = 3;
    }
    return idx;
}

void draw_board_update(draw_board_t *d, bool touch_down, float touch_x, float touch_y)
{
    if (!touch_down) {
        d->touch_was_down = false;
        return;
    }

    int btn = hit_button(d, touch_x, touch_y);
    if (btn >= 0) {
        if (!d->touch_was_down) {
            if (btn == 0) {
                d->color = DRAW_COLOR_RED;
            } else if (btn == 1) {
                d->color = DRAW_COLOR_GREEN;
            } else if (btn == 2) {
                d->color = DRAW_COLOR_BLUE;
            } else {
                clear_paint(d);
            }
            d->dirty = true;
        }
        d->touch_was_down = true;
        return;
    }

    if (!d->touch_was_down) {
        d->last_x = touch_x;
        d->last_y = touch_y;
        stamp_circle(d, touch_x, touch_y);
    } else {
        stroke_to(d, touch_x, touch_y);
    }
    d->touch_was_down = true;
}

static uint16_t rgb888_to_565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static void fill_rect565(uint16_t *fb, int stride, int w, int h,
                         int x0, int y0, int rw, int rh, uint16_t c)
{
    for (int y = y0; y < y0 + rh && y < h; y++) {
        if (y < 0) {
            continue;
        }
        uint16_t *row = fb + y * stride;
        for (int x = x0; x < x0 + rw && x < w; x++) {
            if (x >= 0) {
                row[x] = c;
            }
        }
    }
}

static void blit_paint(draw_board_t *d)
{
    int stride = (int)lv_draw_buf_width_to_stride(d->width, LV_COLOR_FORMAT_RGB565) / 2;
    uint16_t *fb = (uint16_t *)d->buf;
    int ph = paint_h(d);

    for (int y = 0; y < ph; y++) {
        uint16_t *row = fb + y * stride;
        const uint8_t *src = d->rgb + (size_t)y * d->width * 3;
        for (int x = 0; x < d->width; x++) {
            row[x] = rgb888_to_565(src[0], src[1], src[2]);
            src += 3;
        }
    }

    /* Toolbar background */
    fill_rect565(fb, stride, d->width, d->height, 0, ph, d->width, DRAW_TOOLBAR_H, 0x18C3);

    int bw = d->width / 4;
    uint16_t colors[4] = {
        rgb888_to_565(220, 40, 40),
        rgb888_to_565(40, 200, 60),
        rgb888_to_565(40, 90, 230),
        rgb888_to_565(60, 60, 70),
    };
    for (int i = 0; i < 4; i++) {
        int x = i * bw + 4;
        int y = ph + 8;
        int w = bw - 8;
        int h = DRAW_TOOLBAR_H - 16;
        fill_rect565(fb, stride, d->width, d->height, x, y, w, h, colors[i]);
        /* Selection ring */
        if ((i == 0 && d->color == DRAW_COLOR_RED) ||
            (i == 1 && d->color == DRAW_COLOR_GREEN) ||
            (i == 2 && d->color == DRAW_COLOR_BLUE)) {
            uint16_t ring = 0xFFFF;
            fill_rect565(fb, stride, d->width, d->height, x, y, w, 3, ring);
            fill_rect565(fb, stride, d->width, d->height, x, y + h - 3, w, 3, ring);
            fill_rect565(fb, stride, d->width, d->height, x, y, 3, h, ring);
            fill_rect565(fb, stride, d->width, d->height, x + w - 3, y, 3, h, ring);
        }
    }

    /* Labels via LVGL overlay on toolbar text */
}

void draw_board_draw(draw_board_t *d)
{
    if (!d || !d->canvas || !d->buf || !d->rgb) {
        return;
    }

    blit_paint(d);

    /* Text labels for buttons */
    lv_layer_t layer;
    lv_canvas_init_layer(d->canvas, &layer);

    int ph = paint_h(d);
    int bw = d->width / 4;
    static const char *labels[4] = {"RED", "GREEN", "BLUE", "CLEAN"};
    for (int i = 0; i < 4; i++) {
        lv_draw_label_dsc_t lab;
        lv_draw_label_dsc_init(&lab);
        lab.color = lv_color_hex(0xFFFFFF);
        lab.font = &lv_font_montserrat_14;
        lab.text = labels[i];
        lab.opa = LV_OPA_COVER;
        int x = i * bw + 10;
        int y = ph + DRAW_TOOLBAR_H / 2 - 8;
        lv_area_t a = {x, y, x + bw - 20, y + 20};
        lv_draw_label(&layer, &lab, &a);
    }

    lv_canvas_finish_layer(d->canvas, &layer);
    d->dirty = false;
}
