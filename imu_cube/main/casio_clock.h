#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "lvgl.h"

typedef struct {
    lv_obj_t *canvas;
    uint8_t *buf;
    uint16_t width;
    uint16_t height;

    /* Wall clock: seconds-since-midnight at wall_anchor_us. */
    int64_t wall_anchor_us;
    int wall_sec_at_anchor;

    /* Stopwatch */
    bool sw_running;
    int64_t sw_accum_us;
    int64_t sw_start_us;

    bool touch_was_down;
} casio_clock_t;

esp_err_t casio_clock_create(casio_clock_t *c, lv_obj_t *parent, uint16_t w, uint16_t h);
void casio_clock_destroy(casio_clock_t *c);
void casio_clock_reset(casio_clock_t *c);

void casio_clock_toggle_stopwatch(casio_clock_t *c);
void casio_clock_reset_stopwatch(casio_clock_t *c);

void casio_clock_update(casio_clock_t *c, bool touch_down, float dt_s);
void casio_clock_draw(casio_clock_t *c);
