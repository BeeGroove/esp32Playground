#pragma once

#include "esp_err.h"
#include "lvgl.h"

/** Bring up AMOLED panel + LVGL via Waveshare ESP32-S3-Touch-AMOLED-1.8 BSP. */
esp_err_t display_port_start(void);
void display_port_backlight_on(void);
bool display_port_lock(uint32_t timeout_ms);
void display_port_unlock(void);
lv_display_t *display_port_get(void);
