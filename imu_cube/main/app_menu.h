#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "lvgl.h"

#define APP_MENU_COUNT 7

typedef enum {
    APP_MENU_IMU = 0,
    APP_MENU_RUNNER = 1,
    APP_MENU_SPACE = 2,
    APP_MENU_CAT = 3,
    APP_MENU_LIQUID = 4,
    APP_MENU_CLOCK = 5,
    APP_MENU_DRAW = 6,
} app_menu_item_t;

typedef struct {
    lv_obj_t *canvas;
    uint8_t *buf;
    uint16_t width;
    uint16_t height;
    int selected;
    float tilt_accum;
} app_menu_t;

esp_err_t app_menu_create(app_menu_t *m, lv_obj_t *parent, uint16_t w, uint16_t h);
void app_menu_destroy(app_menu_t *m);

/** Advance highlight to the next entry (wraps). */
void app_menu_cycle(app_menu_t *m);
void app_menu_draw(app_menu_t *m);
app_menu_item_t app_menu_selected(const app_menu_t *m);
