#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "lvgl.h"

#define DRAW_BRUSH_R 5
#define DRAW_TOOLBAR_H 64

typedef enum {
    DRAW_COLOR_RED = 0,
    DRAW_COLOR_GREEN = 1,
    DRAW_COLOR_BLUE = 2,
} draw_color_t;

typedef struct {
    lv_obj_t *canvas;
    uint8_t *buf;       /* RGB565 display */
    uint8_t *rgb;       /* RGB888 paint buffer (additive) */
    uint16_t width;
    uint16_t height;
    draw_color_t color;
    bool touch_was_down;
    float last_x;
    float last_y;
    bool dirty;
} draw_board_t;

esp_err_t draw_board_create(draw_board_t *d, lv_obj_t *parent, uint16_t w, uint16_t h);
void draw_board_destroy(draw_board_t *d);
void draw_board_reset(draw_board_t *d);

void draw_board_update(draw_board_t *d, bool touch_down, float touch_x, float touch_y);
void draw_board_draw(draw_board_t *d);
