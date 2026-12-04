#pragma once

#include <stdbool.h>

typedef struct {
    float roll_deg;   /* rotation around X (tilt left/right) */
    float pitch_deg;  /* rotation around Y (tilt forward/back) */
    float yaw_deg;    /* integrated gyro Z (spin) */
} imu_orientation_t;

typedef struct {
    float roll;
    float pitch;
    float yaw;
    bool initialized;
} imu_fusion_t;

void imu_fusion_init(imu_fusion_t *f);
void imu_fusion_reset_yaw(imu_fusion_t *f);

/**
 * Complementary filter update.
 * accel_* in m/s^2, gyro_* in rad/s, dt in seconds.
 */
void imu_fusion_update(imu_fusion_t *f,
                       float ax, float ay, float az,
                       float gx, float gy, float gz,
                       float dt_s,
                       imu_orientation_t *out);
