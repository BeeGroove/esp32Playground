#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "lvgl.h"

typedef struct {
    float x, y, z;
} vec3_t;

typedef struct {
    float x, y, z;
    float yaw_deg;
    float pitch_deg;
    float roll_deg;
} camera3d_t;

typedef struct {
    lv_obj_t *canvas;
    uint8_t *buf;
    uint16_t width;
    uint16_t height;
    float fov_scale;
    camera3d_t cam;
    float time_s;
} scene3d_t;

esp_err_t scene3d_create(scene3d_t *scene, lv_obj_t *parent, uint16_t w, uint16_t h);
void scene3d_destroy(scene3d_t *scene);

/** Reset camera to room center, looking forward. */
void scene3d_reset_camera(scene3d_t *scene);

/**
 * Apply IMU orientation: look around + walk when tilt exceeds deadzone.
 * roll/pitch/yaw in degrees. dt_s for movement integration.
 */
void scene3d_update_camera(scene3d_t *scene,
                           float roll_deg, float pitch_deg, float yaw_deg,
                           float dt_s);

/** Draw room + floating objects for current camera. */
void scene3d_draw(scene3d_t *scene);
