#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "lvgl.h"

typedef struct {
    float x;
    float y;
    float z;
} vec3_t;

typedef struct {
    int16_t x;
    int16_t y;
} point2_t;

typedef struct {
    lv_obj_t *canvas;
    uint8_t *buf;
    uint16_t width;
    uint16_t height;
    float size;
    float distance;
    float fov_scale;
} cube3d_t;

esp_err_t cube3d_create(cube3d_t *cube, lv_obj_t *parent, uint16_t w, uint16_t h);
void cube3d_destroy(cube3d_t *cube);

/**
 * Render a colored cube rotated by Euler angles (degrees).
 * Rotation order: yaw (Z), pitch (Y), roll (X).
 */
void cube3d_draw(cube3d_t *cube, float roll_deg, float pitch_deg, float yaw_deg);
