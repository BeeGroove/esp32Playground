#include "imu_fusion.h"

#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Trust accelerometer more for slow tilts; gyro for short-term dynamics. */
#define ACCEL_WEIGHT 0.02f
#define GYRO_WEIGHT  (1.0f - ACCEL_WEIGHT)

static float rad2deg(float r)
{
    return r * (180.0f / (float)M_PI);
}

static float wrap_pi(float rad)
{
    while (rad > (float)M_PI) {
        rad -= 2.0f * (float)M_PI;
    }
    while (rad < -(float)M_PI) {
        rad += 2.0f * (float)M_PI;
    }
    return rad;
}

void imu_fusion_init(imu_fusion_t *f)
{
    f->roll = 0.0f;
    f->pitch = 0.0f;
    f->yaw = 0.0f;
    f->initialized = false;
}

void imu_fusion_reset_yaw(imu_fusion_t *f)
{
    f->yaw = 0.0f;
}

void imu_fusion_update(imu_fusion_t *f,
                       float ax, float ay, float az,
                       float gx, float gy, float gz,
                       float dt_s,
                       imu_orientation_t *out)
{
    float norm = sqrtf(ax * ax + ay * ay + az * az);
    float accel_roll = f->roll;
    float accel_pitch = f->pitch;

    if (norm > 0.1f) {
        ax /= norm;
        ay /= norm;
        az /= norm;
        /* Board resting flat: Z ~ +g. Pitch/roll from gravity vector. */
        accel_roll = atan2f(ay, az);
        accel_pitch = atan2f(-ax, sqrtf(ay * ay + az * az));
    }

    if (!f->initialized) {
        f->roll = accel_roll;
        f->pitch = accel_pitch;
        f->yaw = 0.0f;
        f->initialized = true;
    } else {
        f->roll = GYRO_WEIGHT * (f->roll + gx * dt_s) + ACCEL_WEIGHT * accel_roll;
        f->pitch = GYRO_WEIGHT * (f->pitch + gy * dt_s) + ACCEL_WEIGHT * accel_pitch;
        f->yaw = wrap_pi(f->yaw + gz * dt_s);
    }

    if (out) {
        out->roll_deg = rad2deg(f->roll);
        out->pitch_deg = rad2deg(f->pitch);
        out->yaw_deg = rad2deg(f->yaw);
    }
}
