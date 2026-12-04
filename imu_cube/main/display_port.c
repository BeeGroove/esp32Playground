#include "display_port.h"

#include "bsp/display.h"
#include "bsp/esp-bsp.h"
#include "esp_check.h"
#include "esp_io_expander.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "display_port";

/* EXIO0 LCD_RESET, EXIO1 (spare), EXIO2 TP_RESET, EXIO6 DSI_PWR_EN (V1 schematic). */
#define EXPANDER_RESET_MASK \
    (IO_EXPANDER_PIN_NUM_0 | IO_EXPANDER_PIN_NUM_1 | IO_EXPANDER_PIN_NUM_2 | IO_EXPANDER_PIN_NUM_6)

static lv_display_t *s_disp;
static esp_lcd_panel_handle_t s_panel;
static esp_lcd_panel_io_handle_t s_io;

#if LVGL_VERSION_MAJOR >= 9
static void rounder_event_cb(lv_event_t *e)
{
    lv_area_t *area = lv_event_get_param(e);
    area->x1 = (area->x1 >> 1) << 1;
    area->y1 = (area->y1 >> 1) << 1;
    area->x2 = ((area->x2 >> 1) << 1) + 1;
    area->y2 = ((area->y2 >> 1) << 1) + 1;
}
#endif

static esp_err_t expander_release_panel(void)
{
    esp_io_expander_handle_t exp = bsp_io_expander_init();
    if (exp == NULL) {
        ESP_LOGW(TAG, "TCA9554 init failed; continuing without expander reset");
        return ESP_ERR_NOT_FOUND;
    }

    ESP_RETURN_ON_ERROR(esp_io_expander_set_dir(exp, EXPANDER_RESET_MASK, IO_EXPANDER_OUTPUT),
                        TAG, "expander dir");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(exp, EXPANDER_RESET_MASK, 0), TAG, "expander low");
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(exp, EXPANDER_RESET_MASK, 1), TAG, "expander high");
    vTaskDelay(pdMS_TO_TICKS(50));
    ESP_LOGI(TAG, "Pulsed TCA9554 EXIO0/1/2/6 (LCD/TP reset + power enable)");
    return ESP_OK;
}

void display_port_backlight_on(void)
{
    esp_err_t err = bsp_display_brightness_set(100);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "brightness set failed: %s", esp_err_to_name(err));
    }
}

esp_err_t display_port_start(void)
{
    ESP_LOGI(TAG, "Starting AMOLED-1.8 QSPI panel (no touch)");

    ESP_RETURN_ON_ERROR(bsp_i2c_init(), TAG, "i2c init");
    (void)expander_release_panel();

    bsp_display_config_t disp_config = {0};
    ESP_RETURN_ON_ERROR(bsp_display_new(&disp_config, &s_panel, &s_io), TAG, "bsp_display_new");

    const lvgl_port_cfg_t lvgl_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    ESP_RETURN_ON_ERROR(lvgl_port_init(&lvgl_cfg), TAG, "lvgl_port_init");

    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = s_io,
        .panel_handle = s_panel,
        .buffer_size = BSP_LCD_H_RES * 40,
        .double_buffer = false,
        .hres = BSP_LCD_H_RES,
        .vres = BSP_LCD_V_RES,
        .monochrome = false,
#if LVGL_VERSION_MAJOR >= 9
        .color_format = LV_COLOR_FORMAT_RGB565,
#endif
        .rotation = {
            .swap_xy = false,
            .mirror_x = false,
            .mirror_y = false,
        },
        .flags = {
            .buff_dma = false,
            .buff_spiram = true,
            .sw_rotate = true,
#if LVGL_VERSION_MAJOR >= 9
            .swap_bytes = true,
#endif
        },
    };

    s_disp = lvgl_port_add_disp(&disp_cfg);
    if (s_disp == NULL) {
        ESP_LOGE(TAG, "lvgl_port_add_disp failed");
        return ESP_FAIL;
    }

#if LVGL_VERSION_MAJOR >= 9
    lv_display_add_event_cb(s_disp, rounder_event_cb, LV_EVENT_INVALIDATE_AREA, NULL);
#endif

    ESP_RETURN_ON_ERROR(bsp_display_brightness_init(), TAG, "brightness init");
    display_port_backlight_on();

    ESP_LOGI(TAG, "Display ready %dx%d", BSP_LCD_H_RES, BSP_LCD_V_RES);
    return ESP_OK;
}

bool display_port_lock(uint32_t timeout_ms)
{
    return lvgl_port_lock(timeout_ms);
}

void display_port_unlock(void)
{
    lvgl_port_unlock();
}

lv_display_t *display_port_get(void)
{
    return s_disp;
}
