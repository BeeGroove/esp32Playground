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
    float player_y;
    float player_vy;
    float ground_y;
    float scroll_x;
    float speed;
    float spawn_timer;
    float elapsed_s;
    int score;
    int best;
    bool alive;
    bool on_ground;
    struct {
        float x;
        float w;
        float h;
        bool active;
    } obstacles[8];
} runner_game_t;

esp_err_t runner_game_create(runner_game_t *g, lv_obj_t *parent, uint16_t w, uint16_t h);
void runner_game_destroy(runner_game_t *g);
void runner_game_reset(runner_game_t *g);
void runner_game_jump(runner_game_t *g);
void runner_game_update(runner_game_t *g, float dt_s);
void runner_game_draw(runner_game_t *g);
