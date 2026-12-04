#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "lvgl.h"

typedef struct {
    lv_obj_t *canvas;
    uint8_t *buf;
    uint16_t width;
    uint16_t height;
} compass_t;

esp_err_t compass_create(compass_t *c, lv_obj_t *parent, uint16_t w, uint16_t h);
void compass_destroy(compass_t *c);

/** Draw compass rose; yaw_deg 0 = North, positive = clockwise when viewed from above. */
void compass_draw(compass_t *c, float yaw_deg);
