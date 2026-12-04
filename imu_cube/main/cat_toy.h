#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "lvgl.h"

#define CAT_HEART_MAX 12

typedef struct {
    float x, y;
    float vy;
    float life;
    bool active;
} cat_heart_t;

typedef struct {
    lv_obj_t *canvas;
    uint8_t *buf;
    uint16_t width;
    uint16_t height;
    float time_s;
    float eye_x;
    float eye_y;
    float lean;
    float mood;
    float reaction_t;
    int reaction;
    int blink_phase;
    float shake_energy;
    bool touched;
    float touch_x;
    float touch_y;
    bool touch_prev;
    float touch_prev_x;
    float touch_prev_y;
    float swipe_dist;
    int pets;
    bool upside_down;
    cat_heart_t hearts[CAT_HEART_MAX];
} cat_toy_t;

esp_err_t cat_toy_create(cat_toy_t *c, lv_obj_t *parent, uint16_t w, uint16_t h);
void cat_toy_destroy(cat_toy_t *c);
void cat_toy_reset(cat_toy_t *c);

/**
 * roll/pitch in deg, gyro rates in dps.
 * touch_down + coords in screen space (or false if none).
 * boop: button short-press substitute for a nose tap.
 */
void cat_toy_update(cat_toy_t *c,
                    float roll_deg, float pitch_deg,
                    float gx, float gy, float gz,
                    bool touch_down, float touch_x, float touch_y,
                    bool boop, float dt_s);
void cat_toy_draw(cat_toy_t *c);
