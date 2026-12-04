#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "driver/gpio.h"

#include "bsp/esp-bsp.h"
#include "lvgl.h"
#include "qmi8658.h"

#include "app_menu.h"
#include "casio_clock.h"
#include "cat_toy.h"
#include "compass.h"
#include "cube3d.h"
#include "display_port.h"
#include "draw_board.h"
#include "liquid_sim.h"
#include "runner_game.h"
#include "space_game.h"

static const char *TAG = "imu_cube";

#define FRAME_DELAY_MS 16
#define BOOT_BUTTON_GPIO GPIO_NUM_0
#define IMU_CH_COUNT 7
#define HUD_HEIGHT 210
#define HOLD_MS 700

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef enum {
    APP_MODE_MENU = 0,
    APP_MODE_IMU,
    APP_MODE_RUNNER,
    APP_MODE_SPACE,
    APP_MODE_CAT,
    APP_MODE_LIQUID,
    APP_MODE_CLOCK,
    APP_MODE_DRAW,
} app_mode_t;

typedef struct {
    float min;
    float max;
    float cur;
    bool primed;
} imu_stat_t;

typedef struct {
    const char *name;
    const char *unit;
    lv_obj_t *row;
    lv_obj_t *label;
    lv_obj_t *bar;
} imu_channel_ui_t;

static void init_boot_button(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << BOOT_BUTTON_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
}

static bool boot_pressed(void)
{
    return gpio_get_level(BOOT_BUTTON_GPIO) == 0;
}

static void imu_stat_reset(imu_stat_t *s)
{
    s->min = 0.0f;
    s->max = 0.0f;
    s->cur = 0.0f;
    s->primed = false;
}

static void imu_stat_update(imu_stat_t *s, float v)
{
    s->cur = v;
    if (!s->primed) {
        s->min = v;
        s->max = v;
        s->primed = true;
        return;
    }
    if (v < s->min) {
        s->min = v;
    }
    if (v > s->max) {
        s->max = v;
    }
}

static void format_fixed(char *out, size_t out_len, float v, int width)
{
    int neg = (v < 0.0f);
    float a = neg ? -v : v;
    int ip = (int)a;
    int fp = (int)((a - (float)ip) * 100.0f + 0.5f);
    if (fp >= 100) {
        ip += 1;
        fp = 0;
    }

    char num[24];
    snprintf(num, sizeof(num), "%s%d.%02d", neg ? "-" : "", ip, fp);

    int len = (int)strlen(num);
    int pad = width - len;
    if (pad < 0) {
        pad = 0;
    }
    if ((size_t)(pad + len + 1) > out_len) {
        pad = (int)out_len - len - 1;
        if (pad < 0) {
            pad = 0;
        }
    }
    memset(out, ' ', (size_t)pad);
    memcpy(out + pad, num, (size_t)len + 1);
}

static lv_obj_t *create_imu_hud(lv_obj_t *parent, imu_channel_ui_t *ui, uint16_t screen_h)
{
    static const char *names[IMU_CH_COUNT] = {
        "Ax", "Ay", "Az", "Gx", "Gy", "Gz", "T",
    };
    static const char *units[IMU_CH_COUNT] = {
        "m/s2", "m/s2", "m/s2", "dps", "dps", "dps", "C",
    };

    uint16_t hud_h = HUD_HEIGHT;
    if (hud_h > screen_h / 2) {
        hud_h = screen_h / 2;
    }

    lv_obj_t *panel = lv_obj_create(parent);
    lv_obj_set_size(panel, lv_pct(100), hud_h);
    lv_obj_align(panel, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x0A1018), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_radius(panel, 0, 0);
    lv_obj_set_style_pad_all(panel, 6, 0);
    lv_obj_set_style_pad_row(panel, 2, 0);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *header = lv_label_create(panel);
    lv_label_set_text(header, "ch    min      cur      max   tap:reset hold:menu");
    lv_obj_set_style_text_color(header, lv_color_hex(0x7F8C8D), 0);
    lv_obj_set_style_text_font(header, &lv_font_montserrat_14, 0);

    for (int i = 0; i < IMU_CH_COUNT; i++) {
        ui[i].name = names[i];
        ui[i].unit = units[i];

        ui[i].row = lv_obj_create(panel);
        lv_obj_set_width(ui[i].row, lv_pct(100));
        lv_obj_set_height(ui[i].row, 24);
        lv_obj_set_style_bg_opa(ui[i].row, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(ui[i].row, 0, 0);
        lv_obj_set_style_pad_all(ui[i].row, 0, 0);
        lv_obj_set_flex_flow(ui[i].row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(ui[i].row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(ui[i].row, 6, 0);
        lv_obj_remove_flag(ui[i].row, LV_OBJ_FLAG_SCROLLABLE);

        ui[i].label = lv_label_create(ui[i].row);
        lv_obj_set_width(ui[i].label, 250);
        lv_obj_set_style_text_color(ui[i].label, lv_color_hex(0xECF0F1), 0);
        lv_obj_set_style_text_font(ui[i].label, &lv_font_montserrat_14, 0);
        lv_label_set_text_fmt(ui[i].label, "%-2s  %7s %7s %7s", names[i], "0.00", "0.00", "0.00");

        ui[i].bar = lv_bar_create(ui[i].row);
        lv_obj_set_size(ui[i].bar, 90, 10);
        lv_bar_set_range(ui[i].bar, 0, 1000);
        lv_bar_set_value(ui[i].bar, 500, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(ui[i].bar, lv_color_hex(0x2C3E50), LV_PART_MAIN);
        lv_obj_set_style_bg_color(ui[i].bar, lv_color_hex(0x3498DB), LV_PART_INDICATOR);
    }

    return panel;
}

static void raw_tilt_deg(float ax, float ay, float az, float *roll_deg, float *pitch_deg)
{
    *roll_deg = atan2f(ay, az) * (180.0f / (float)M_PI);
    *pitch_deg = atan2f(-ax, sqrtf(ay * ay + az * az)) * (180.0f / (float)M_PI);
}

static float wrap_deg(float deg)
{
    while (deg > 180.0f) {
        deg -= 360.0f;
    }
    while (deg < -180.0f) {
        deg += 360.0f;
    }
    return deg;
}

static void update_imu_hud(imu_channel_ui_t *ui, const imu_stat_t *stats)
{
    for (int i = 0; i < IMU_CH_COUNT; i++) {
        char min_s[16], cur_s[16], max_s[16], line[64];
        format_fixed(min_s, sizeof(min_s), stats[i].min, 7);
        format_fixed(cur_s, sizeof(cur_s), stats[i].cur, 7);
        format_fixed(max_s, sizeof(max_s), stats[i].max, 7);
        snprintf(line, sizeof(line), "%-2s  %s %s %s", ui[i].name, min_s, cur_s, max_s);
        lv_label_set_text(ui[i].label, line);

        float span = stats[i].max - stats[i].min;
        int32_t bar_v = 500;
        if (stats[i].primed && span > 1e-4f) {
            bar_v = (int32_t)(((stats[i].cur - stats[i].min) / span) * 1000.0f);
            if (bar_v < 0) {
                bar_v = 0;
            }
            if (bar_v > 1000) {
                bar_v = 1000;
            }
        }
        lv_bar_set_value(ui[i].bar, bar_v, LV_ANIM_OFF);
    }
}

static void hide(lv_obj_t *obj)
{
    if (obj) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

static void show(lv_obj_t *obj)
{
    if (obj) {
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

static void show_mode(app_mode_t mode,
                      app_menu_t *menu,
                      cube3d_t *cube,
                      compass_t *compass,
                      lv_obj_t *hud,
                      runner_game_t *runner,
                      space_game_t *space,
                      cat_toy_t *cat,
                      liquid_sim_t *liquid,
                      casio_clock_t *casio,
                      draw_board_t *draw)
{
    hide(menu->canvas);
    hide(cube->canvas);
    hide(compass->canvas);
    hide(hud);
    hide(runner->canvas);
    hide(space->canvas);
    hide(cat->canvas);
    hide(liquid->canvas);
    hide(casio->canvas);
    hide(draw->canvas);

    switch (mode) {
    case APP_MODE_MENU:
        show(menu->canvas);
        break;
    case APP_MODE_IMU:
        show(cube->canvas);
        show(compass->canvas);
        show(hud);
        break;
    case APP_MODE_RUNNER:
        show(runner->canvas);
        break;
    case APP_MODE_SPACE:
        show(space->canvas);
        break;
    case APP_MODE_CAT:
        show(cat->canvas);
        break;
    case APP_MODE_LIQUID:
        show(liquid->canvas);
        break;
    case APP_MODE_CLOCK:
        show(casio->canvas);
        break;
    case APP_MODE_DRAW:
        show(draw->canvas);
        break;
    }
}

static void enter_mode(app_mode_t *mode, app_mode_t next,
                       app_menu_t *menu, cube3d_t *cube, compass_t *compass, lv_obj_t *hud,
                       runner_game_t *runner, space_game_t *space, cat_toy_t *cat,
                       liquid_sim_t *liquid, casio_clock_t *casio, draw_board_t *draw,
                       float *yaw_deg, imu_stat_t *stats)
{
    *mode = next;
    if (next == APP_MODE_RUNNER) {
        runner_game_reset(runner);
    } else if (next == APP_MODE_SPACE) {
        space_game_reset(space);
    } else if (next == APP_MODE_CAT) {
        cat_toy_reset(cat);
    } else if (next == APP_MODE_LIQUID) {
        liquid_sim_reset(liquid);
    } else if (next == APP_MODE_CLOCK) {
        (void)casio; /* keep wall + stopwatch running across visits */
    } else if (next == APP_MODE_DRAW) {
        /* Keep drawing across visits; only reset toolbar selection. */
        (void)draw;
    } else if (next == APP_MODE_IMU) {
        *yaw_deg = 0.0f;
        for (int i = 0; i < IMU_CH_COUNT; i++) {
            imu_stat_reset(&stats[i]);
        }
    } else if (next == APP_MODE_MENU) {
        menu->tilt_accum = 0.0f;
    }

    if (display_port_lock(pdMS_TO_TICKS(80))) {
        show_mode(next, menu, cube, compass, hud, runner, space, cat, liquid, casio, draw);
        display_port_unlock();
    }
}

/** Soft-read capacitive touch if present (FT3168 0x38 or CST816 0x15). */
static bool poll_touch(float *x, float *y)
{
    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    if (!bus) {
        return false;
    }

    const uint8_t addrs[] = {0x38, 0x15};
    for (size_t a = 0; a < sizeof(addrs); a++) {
        i2c_device_config_t cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = addrs[a],
            .scl_speed_hz = 100000,
        };
        i2c_master_dev_handle_t dev = NULL;
        if (i2c_master_bus_add_device(bus, &cfg, &dev) != ESP_OK) {
            continue;
        }

        bool ok = false;
        if (addrs[a] == 0x38) {
            uint8_t reg = 0x02;
            uint8_t buf[5] = {0};
            if (i2c_master_transmit_receive(dev, &reg, 1, buf, sizeof(buf), 40) == ESP_OK) {
                uint8_t pts = buf[0] & 0x0F;
                if (pts >= 1) {
                    *x = (float)(((buf[1] & 0x0F) << 8) | buf[2]);
                    *y = (float)(((buf[3] & 0x0F) << 8) | buf[4]);
                    ok = true;
                }
            }
        } else {
            uint8_t reg = 0x02;
            uint8_t buf[5] = {0};
            if (i2c_master_transmit_receive(dev, &reg, 1, buf, sizeof(buf), 40) == ESP_OK) {
                if (buf[0] != 0 && buf[0] != 0xFF) {
                    *x = (float)(((buf[1] & 0x0F) << 8) | buf[2]);
                    *y = (float)(((buf[3] & 0x0F) << 8) | buf[4]);
                    ok = (*x > 0.0f || *y > 0.0f);
                }
            }
        }
        i2c_master_bus_rm_device(dev);
        if (ok) {
            return true;
        }
    }
    return false;
}

static bool read_imu_sample(qmi8658_dev_t *imu, qmi8658_data_t *sample)
{
    bool ready = false;
    if (qmi8658_is_data_ready(imu, &ready) != ESP_OK || !ready) {
        return false;
    }
    return qmi8658_read_sensor_data(imu, sample) == ESP_OK;
}

static void cube_task(void *arg)
{
    qmi8658_dev_t *imu = (qmi8658_dev_t *)arg;
    app_menu_t menu;
    cube3d_t cube;
    compass_t compass;
    runner_game_t runner;
    space_game_t space;
    cat_toy_t cat;
    liquid_sim_t liquid;
    casio_clock_t casio;
    draw_board_t draw;
    imu_stat_t stats[IMU_CH_COUNT];
    imu_channel_ui_t ui[IMU_CH_COUNT];
    float yaw_deg = 0.0f;
    app_mode_t mode = APP_MODE_MENU;

    bool btn_down = false;
    bool hold_fired = false;
    int64_t press_start_us = 0;
    bool cat_boop = false;

    for (int i = 0; i < IMU_CH_COUNT; i++) {
        imu_stat_reset(&stats[i]);
    }

    uint16_t w = 0;
    uint16_t h = 0;
    while (w == 0 || h == 0) {
        if (display_port_lock(pdMS_TO_TICKS(200))) {
            w = lv_display_get_horizontal_resolution(NULL);
            h = lv_display_get_vertical_resolution(NULL);
            display_port_unlock();
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    if (!display_port_lock(pdMS_TO_TICKS(1000))) {
        ESP_LOGE(TAG, "Failed to lock display for UI setup");
        vTaskDelete(NULL);
        return;
    }

    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x101820), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    uint16_t top_h = (h > HUD_HEIGHT) ? (uint16_t)(h - HUD_HEIGHT) : (uint16_t)(h / 2);
    top_h = (uint16_t)(top_h & ~1u);
    uint16_t left_w = (uint16_t)((w / 2) & ~1u);
    uint16_t right_w = (uint16_t)((w - left_w) & ~1u);

    ESP_ERROR_CHECK(app_menu_create(&menu, screen, w, h));
    lv_obj_align(menu.canvas, LV_ALIGN_TOP_LEFT, 0, 0);

    ESP_ERROR_CHECK(cube3d_create(&cube, screen, left_w, top_h));
    lv_obj_align(cube.canvas, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_add_flag(cube.canvas, LV_OBJ_FLAG_HIDDEN);

    ESP_ERROR_CHECK(compass_create(&compass, screen, right_w, top_h));
    lv_obj_align(compass.canvas, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_obj_add_flag(compass.canvas, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *hud = create_imu_hud(screen, ui, h);

    ESP_ERROR_CHECK(runner_game_create(&runner, screen, w, h));
    lv_obj_align(runner.canvas, LV_ALIGN_TOP_LEFT, 0, 0);

    ESP_ERROR_CHECK(space_game_create(&space, screen, w, h));
    lv_obj_align(space.canvas, LV_ALIGN_TOP_LEFT, 0, 0);

    ESP_ERROR_CHECK(cat_toy_create(&cat, screen, w, h));
    lv_obj_align(cat.canvas, LV_ALIGN_TOP_LEFT, 0, 0);

    ESP_ERROR_CHECK(liquid_sim_create(&liquid, screen, w, h));
    lv_obj_align(liquid.canvas, LV_ALIGN_TOP_LEFT, 0, 0);

    ESP_ERROR_CHECK(casio_clock_create(&casio, screen, w, h));
    lv_obj_align(casio.canvas, LV_ALIGN_TOP_LEFT, 0, 0);

    ESP_ERROR_CHECK(draw_board_create(&draw, screen, w, h));
    lv_obj_align(draw.canvas, LV_ALIGN_TOP_LEFT, 0, 0);

    show_mode(APP_MODE_MENU, &menu, &cube, &compass, hud, &runner, &space, &cat, &liquid, &casio, &draw);
    display_port_unlock();

    int64_t last_us = esp_timer_get_time();
    qmi8658_data_t sample = {0};
    float roll_deg = 0.0f;
    float pitch_deg = 0.0f;

    while (1) {
        int64_t now_us = esp_timer_get_time();
        float dt = (now_us - last_us) / 1000000.0f;
        last_us = now_us;
        if (dt <= 0.0f || dt > 0.1f) {
            dt = FRAME_DELAY_MS / 1000.0f;
        }

        bool have_imu = read_imu_sample(imu, &sample);
        if (have_imu) {
            raw_tilt_deg(sample.accelX, sample.accelY, sample.accelZ, &roll_deg, &pitch_deg);
        }

        /* Hold → menu from anywhere. Press edge actions differ by mode. */
        bool pressed = boot_pressed();
        if (pressed && !btn_down) {
            press_start_us = now_us;
            hold_fired = false;
            if (mode == APP_MODE_RUNNER) {
                runner_game_jump(&runner); /* jump on press */
            } else if (mode == APP_MODE_SPACE && !space.alive) {
                space_game_reset(&space);
            } else if (mode == APP_MODE_CAT) {
                cat_boop = true; /* button = nose boop */
            }
        } else if (pressed && btn_down && !hold_fired) {
            if ((now_us - press_start_us) >= (HOLD_MS * 1000)) {
                hold_fired = true;
                cat_boop = false;
                if (mode == APP_MODE_MENU) {
                    app_menu_item_t item = app_menu_selected(&menu);
                    app_mode_t next = APP_MODE_CAT;
                    if (item == APP_MENU_IMU) {
                        next = APP_MODE_IMU;
                    } else if (item == APP_MENU_RUNNER) {
                        next = APP_MODE_RUNNER;
                    } else if (item == APP_MENU_SPACE) {
                        next = APP_MODE_SPACE;
                    } else if (item == APP_MENU_CAT) {
                        next = APP_MODE_CAT;
                    } else if (item == APP_MENU_LIQUID) {
                        next = APP_MODE_LIQUID;
                    } else if (item == APP_MENU_CLOCK) {
                        next = APP_MODE_CLOCK;
                    } else if (item == APP_MENU_DRAW) {
                        next = APP_MODE_DRAW;
                    }
                    enter_mode(&mode, next, &menu, &cube, &compass, hud,
                               &runner, &space, &cat, &liquid, &casio, &draw, &yaw_deg, stats);
                    ESP_LOGI(TAG, "Opened menu %d", (int)item);
                } else {
                    enter_mode(&mode, APP_MODE_MENU, &menu, &cube, &compass, hud,
                               &runner, &space, &cat, &liquid, &casio, &draw, &yaw_deg, stats);
                    ESP_LOGI(TAG, "Back to menu");
                }
            }
        } else if (!pressed && btn_down && !hold_fired) {
            if (mode == APP_MODE_MENU) {
                app_menu_cycle(&menu);
            } else if (mode == APP_MODE_IMU) {
                yaw_deg = 0.0f;
                for (int i = 0; i < IMU_CH_COUNT; i++) {
                    imu_stat_reset(&stats[i]);
                }
            } else if (mode == APP_MODE_CLOCK) {
                casio_clock_toggle_stopwatch(&casio);
            }
        }
        btn_down = pressed;

        if (mode == APP_MODE_MENU) {
            if (display_port_lock(pdMS_TO_TICKS(FRAME_DELAY_MS))) {
                app_menu_draw(&menu);
                display_port_unlock();
            }
        } else if (mode == APP_MODE_RUNNER) {
            runner_game_update(&runner, dt);
            if (display_port_lock(pdMS_TO_TICKS(FRAME_DELAY_MS))) {
                runner_game_draw(&runner);
                display_port_unlock();
            }
        } else if (mode == APP_MODE_SPACE) {
            float steer = roll_deg;
            if (steer > 90.0f) {
                steer -= 180.0f;
            } else if (steer < -90.0f) {
                steer += 180.0f;
            }
            space_game_update(&space, -steer, dt);
            if (display_port_lock(pdMS_TO_TICKS(FRAME_DELAY_MS))) {
                space_game_draw(&space);
                display_port_unlock();
            }
        } else if (mode == APP_MODE_CAT) {
            float tx = 0.0f, ty = 0.0f;
            bool touching = poll_touch(&tx, &ty);
            float gx = have_imu ? sample.gyroX : 0.0f;
            float gy = have_imu ? sample.gyroY : 0.0f;
            float gz = have_imu ? sample.gyroZ : 0.0f;
            cat_toy_update(&cat, roll_deg, pitch_deg, gx, gy, gz,
                           touching, tx, ty, cat_boop, dt);
            cat_boop = false;
            if (display_port_lock(pdMS_TO_TICKS(FRAME_DELAY_MS))) {
                cat_toy_draw(&cat);
                display_port_unlock();
            }
        } else if (mode == APP_MODE_LIQUID) {
            float ax = have_imu ? sample.accelX : 0.0f;
            float ay = have_imu ? sample.accelY : 0.0f;
            float az = have_imu ? sample.accelZ : 9.8f;
            liquid_sim_update(&liquid, ax, ay, az, dt);
            if (display_port_lock(pdMS_TO_TICKS(FRAME_DELAY_MS))) {
                liquid_sim_draw(&liquid);
                display_port_unlock();
            }
        } else if (mode == APP_MODE_CLOCK) {
            float tx = 0.0f, ty = 0.0f;
            bool touching = poll_touch(&tx, &ty);
            casio_clock_update(&casio, touching, dt);
            if (display_port_lock(pdMS_TO_TICKS(FRAME_DELAY_MS))) {
                casio_clock_draw(&casio);
                display_port_unlock();
            }
        } else if (mode == APP_MODE_DRAW) {
            float tx = 0.0f, ty = 0.0f;
            bool touching = poll_touch(&tx, &ty);
            draw_board_update(&draw, touching, tx, ty);
            if (display_port_lock(pdMS_TO_TICKS(FRAME_DELAY_MS))) {
                draw_board_draw(&draw);
                display_port_unlock();
            }
        } else if (mode == APP_MODE_IMU && have_imu) {
            yaw_deg = wrap_deg(yaw_deg + sample.gyroZ * dt);
            imu_stat_update(&stats[0], sample.accelX);
            imu_stat_update(&stats[1], sample.accelY);
            imu_stat_update(&stats[2], sample.accelZ);
            imu_stat_update(&stats[3], sample.gyroX);
            imu_stat_update(&stats[4], sample.gyroY);
            imu_stat_update(&stats[5], sample.gyroZ);
            imu_stat_update(&stats[6], sample.temperature);

            if (display_port_lock(pdMS_TO_TICKS(FRAME_DELAY_MS))) {
                /* Board axes: swap so on-screen tilt matches physical X/Y. */
                cube3d_draw(&cube, -pitch_deg, -roll_deg, yaw_deg);
                compass_draw(&compass, yaw_deg);
                update_imu_hud(ui, stats);
                display_port_unlock();
            }
        }

        vTaskDelay(pdMS_TO_TICKS(FRAME_DELAY_MS));
    }
}

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_ERROR_CHECK(display_port_start());

    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    qmi8658_dev_t *imu = calloc(1, sizeof(qmi8658_dev_t));
    if (!imu) {
        ESP_LOGE(TAG, "Out of memory for IMU device");
        return;
    }

    ESP_ERROR_CHECK(qmi8658_init(imu, bus, QMI8658_ADDRESS_HIGH));
    qmi8658_set_accel_range(imu, QMI8658_ACCEL_RANGE_8G);
    qmi8658_set_accel_odr(imu, QMI8658_ACCEL_ODR_500HZ);
    qmi8658_set_accel_unit_mps2(imu, true);
    qmi8658_set_gyro_range(imu, QMI8658_GYRO_RANGE_512DPS);
    qmi8658_set_gyro_odr(imu, QMI8658_GYRO_ODR_500HZ);
    qmi8658_set_gyro_unit_dps(imu, true);

    init_boot_button();

    ESP_LOGI(TAG, "Boot menu: Cube / Runner / Space / Cat / Liquid / Clock / Draw");
    xTaskCreatePinnedToCore(cube_task, "cube_task", 16384, imu, 5, NULL, 1);
}
