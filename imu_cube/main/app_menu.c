#include "app_menu.h"

#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"

static const char *TAG = "menu";

static const char *ITEMS[APP_MENU_COUNT] = {
    "Data",
    "Runner",
    "Space",
    "Cat",
    "Liquid",
    "Clock",
    "Draw",
};

esp_err_t app_menu_create(app_menu_t *m, lv_obj_t *parent, uint16_t w, uint16_t h)
{
    memset(m, 0, sizeof(*m));
    m->width = w;
    m->height = h;
    m->selected = 0;

    size_t buf_size = LV_CANVAS_BUF_SIZE(w, h, 16, LV_DRAW_BUF_STRIDE_ALIGN);
    m->buf = heap_caps_malloc(buf_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!m->buf) {
        m->buf = heap_caps_malloc(buf_size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    if (!m->buf) {
        ESP_LOGE(TAG, "alloc failed");
        return ESP_ERR_NO_MEM;
    }

    m->canvas = lv_canvas_create(parent);
    if (!m->canvas) {
        heap_caps_free(m->buf);
        m->buf = NULL;
        return ESP_FAIL;
    }
    lv_canvas_set_buffer(m->canvas, m->buf, w, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_remove_flag(m->canvas, LV_OBJ_FLAG_SCROLLABLE);
    return ESP_OK;
}

void app_menu_destroy(app_menu_t *m)
{
    if (!m) {
        return;
    }
    if (m->canvas) {
        lv_obj_delete(m->canvas);
        m->canvas = NULL;
    }
    if (m->buf) {
        heap_caps_free(m->buf);
        m->buf = NULL;
    }
}

void app_menu_cycle(app_menu_t *m)
{
    m->selected++;
    if (m->selected >= APP_MENU_COUNT) {
        m->selected = 0;
    }
    m->tilt_accum = 0.0f;
}

app_menu_item_t app_menu_selected(const app_menu_t *m)
{
    return (app_menu_item_t)m->selected;
}

void app_menu_draw(app_menu_t *m)
{
    if (!m || !m->canvas) {
        return;
    }

    lv_canvas_fill_bg(m->canvas, lv_color_hex(0x0B1220), LV_OPA_COVER);
    lv_layer_t layer;
    lv_canvas_init_layer(m->canvas, &layer);

    lv_draw_label_dsc_t title;
    lv_draw_label_dsc_init(&title);
    title.color = lv_color_hex(0x5CE1E6);
    title.font = &lv_font_montserrat_14;
    title.text = "SELECT";
    title.opa = LV_OPA_COVER;
    lv_area_t ta = {20, 24, m->width - 20, 48};
    lv_draw_label(&layer, &title, &ta);

    title.color = lv_color_hex(0x7F8C8D);
    title.text = "click: next   hold: open";
    lv_area_t ha = {20, 50, m->width - 20, 72};
    lv_draw_label(&layer, &title, &ha);

    /* Per-row buffers: lv_draw_label keeps text pointers until finish_layer. */
    char lines[APP_MENU_COUNT][48];
    int row_h = 38;
    int start_y = 78;
    for (int i = 0; i < APP_MENU_COUNT; i++) {
        int y = start_y + i * row_h;
        bool sel = (i == m->selected);

        lv_draw_rect_dsc_t box;
        lv_draw_rect_dsc_init(&box);
        box.bg_color = lv_color_hex(sel ? 0x1A3A4A : 0x15202B);
        box.bg_opa = LV_OPA_COVER;
        box.border_color = lv_color_hex(sel ? 0x5CE1E6 : 0x2C3E50);
        box.border_width = sel ? 2 : 1;
        box.radius = 6;
        lv_area_t ba = {24, y, m->width - 24, y + row_h - 10};
        lv_draw_rect(&layer, &box, &ba);

        snprintf(lines[i], sizeof(lines[i]), "%s  %s", sel ? ">" : " ", ITEMS[i]);

        lv_draw_label_dsc_t lab;
        lv_draw_label_dsc_init(&lab);
        lab.color = lv_color_hex(sel ? 0xECF0F1 : 0x95A5A6);
        lab.font = &lv_font_montserrat_14;
        lab.text = lines[i];
        lab.opa = LV_OPA_COVER;
        lv_area_t la = {40, y + 12, m->width - 40, y + 36};
        lv_draw_label(&layer, &lab, &la);
    }

    title.color = lv_color_hex(0x5A6A7A);
    title.text = "hold BOOT: back to menu";
    lv_area_t fa = {20, m->height - 36, m->width - 20, m->height - 12};
    lv_draw_label(&layer, &title, &fa);

    lv_canvas_finish_layer(m->canvas, &layer);
}
