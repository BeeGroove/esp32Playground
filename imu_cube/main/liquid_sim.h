#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "lvgl.h"

#define LIQUID_PARTICLE_SIZE 10
#define LIQUID_PARTICLE_COUNT 100
#define LIQUID_CELL          10

typedef struct {
    float x, y;
    float vx, vy;
} liquid_particle_t;

typedef struct {
    lv_obj_t *canvas;
    uint8_t *buf;
    uint16_t width;
    uint16_t height;
    liquid_particle_t *particles;
    int16_t *grid_head; /* grid_w*grid_h, -1 = empty */
    int16_t *grid_next; /* per-particle linked list */
    int grid_w;
    int grid_h;
    int count;
} liquid_sim_t;

esp_err_t liquid_sim_create(liquid_sim_t *s, lv_obj_t *parent, uint16_t w, uint16_t h);
void liquid_sim_destroy(liquid_sim_t *s);
void liquid_sim_reset(liquid_sim_t *s);

/** Gravity from accel (m/s^2). Fixed 100 particles. */
void liquid_sim_update(liquid_sim_t *s, float ax, float ay, float az, float dt_s);
void liquid_sim_draw(liquid_sim_t *s);
