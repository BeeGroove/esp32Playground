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
    float ship_x;
    float fire_timer;
    float spawn_timer;
    float elapsed_s;
    float difficulty;
    int score;
    int best;
    bool alive;
    struct {
        float x, y;
        bool active;
    } bullets[16];
    struct {
        float x, y;
        float vy;
        bool active;
    } enemies[10];
} space_game_t;

esp_err_t space_game_create(space_game_t *g, lv_obj_t *parent, uint16_t w, uint16_t h);
void space_game_destroy(space_game_t *g);
void space_game_reset(space_game_t *g);

/** roll_deg from IMU steers left/right. */
void space_game_update(space_game_t *g, float roll_deg, float dt_s);
void space_game_draw(space_game_t *g);
