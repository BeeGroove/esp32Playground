#include "runner_game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"

static const char *TAG = "runner";

#define PLAYER_X      48.0f
#define PLAYER_SIZE   18.0f
#define GRAVITY       2000.0f
#define JUMP_V        (-780.0f)
#define BASE_SPEED    100.0f
#define MAX_SPEED     380.0f
#define MAX_OBSTACLES 8

esp_err_t runner_game_create(runner_game_t *g, lv_obj_t *parent, uint16_t w, uint16_t h)
{
    memset(g, 0, sizeof(*g));
    g->width = w;
    g->height = h;
    g->ground_y = (float)h * 0.72f;
    g->best = 0;

    size_t buf_size = LV_CANVAS_BUF_SIZE(w, h, 16, LV_DRAW_BUF_STRIDE_ALIGN);
    g->buf = heap_caps_malloc(buf_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!g->buf) {
        g->buf = heap_caps_malloc(buf_size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    if (!g->buf) {
        ESP_LOGE(TAG, "canvas alloc failed");
        return ESP_ERR_NO_MEM;
    }

    g->canvas = lv_canvas_create(parent);
    if (!g->canvas) {
        heap_caps_free(g->buf);
        g->buf = NULL;
        return ESP_FAIL;
    }
    lv_canvas_set_buffer(g->canvas, g->buf, w, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_remove_flag(g->canvas, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g->canvas, LV_OBJ_FLAG_HIDDEN);

    runner_game_reset(g);
    return ESP_OK;
}

void runner_game_destroy(runner_game_t *g)
{
    if (!g) {
        return;
    }
    if (g->canvas) {
        lv_obj_delete(g->canvas);
        g->canvas = NULL;
    }
    if (g->buf) {
        heap_caps_free(g->buf);
        g->buf = NULL;
    }
}

void runner_game_reset(runner_game_t *g)
{
    g->player_y = g->ground_y - PLAYER_SIZE;
    g->player_vy = 0.0f;
    g->scroll_x = 0.0f;
    g->speed = BASE_SPEED;
    g->spawn_timer = 1.6f;
    g->elapsed_s = 0.0f;
    g->score = 0;
    g->alive = true;
    g->on_ground = true;
    for (int i = 0; i < MAX_OBSTACLES; i++) {
        g->obstacles[i].active = false;
    }
}

void runner_game_jump(runner_game_t *g)
{
    if (!g->alive) {
        runner_game_reset(g);
        return;
    }
    if (g->on_ground) {
        g->player_vy = JUMP_V;
        g->on_ground = false;
    }
}

static void spawn_obstacle(runner_game_t *g)
{
    for (int i = 0; i < MAX_OBSTACLES; i++) {
        if (g->obstacles[i].active) {
            continue;
        }
        uint32_t r = esp_random();
        /* Start small; grow slightly as the run accelerates. */
        float grow = g->elapsed_s * 0.35f;
        if (grow > 14.0f) {
            grow = 14.0f;
        }
        float h = 10.0f + (float)(r % 12) + grow;
        float w = 9.0f + (float)((r >> 8) % 10) + grow * 0.4f;
        g->obstacles[i].active = true;
        g->obstacles[i].x = (float)g->width + 10.0f;
        g->obstacles[i].w = w;
        g->obstacles[i].h = h;
        return;
    }
}

void runner_game_update(runner_game_t *g, float dt_s)
{
    if (!g->alive) {
        return;
    }

    g->elapsed_s += dt_s;
    /* Continuous ramp: time + distance. */
    g->speed = BASE_SPEED + g->elapsed_s * 8.5f + (float)g->score * 0.55f;
    if (g->speed > MAX_SPEED) {
        g->speed = MAX_SPEED;
    }

    g->scroll_x += g->speed * dt_s;
    g->score = (int)(g->scroll_x / 20.0f);
    if (g->score > g->best) {
        g->best = g->score;
    }

    g->player_vy += GRAVITY * dt_s;
    g->player_y += g->player_vy * dt_s;
    float floor_y = g->ground_y - PLAYER_SIZE;
    if (g->player_y >= floor_y) {
        g->player_y = floor_y;
        g->player_vy = 0.0f;
        g->on_ground = true;
    }

    g->spawn_timer -= dt_s;
    if (g->spawn_timer <= 0.0f) {
        spawn_obstacle(g);
        float gap = 1.55f - g->elapsed_s * 0.035f + (float)(esp_random() % 80) / 100.0f;
        if (gap < 0.55f) {
            gap = 0.55f;
        }
        g->spawn_timer = gap;
    }

    float px = PLAYER_X;
    float py = g->player_y;
    float pw = PLAYER_SIZE;
    float ph = PLAYER_SIZE;

    for (int i = 0; i < MAX_OBSTACLES; i++) {
        if (!g->obstacles[i].active) {
            continue;
        }
        g->obstacles[i].x -= g->speed * dt_s;
        if (g->obstacles[i].x + g->obstacles[i].w < -4.0f) {
            g->obstacles[i].active = false;
            continue;
        }

        float ox = g->obstacles[i].x;
        float oy = g->ground_y - g->obstacles[i].h;
        float ow = g->obstacles[i].w;
        float oh = g->obstacles[i].h;

        bool hit = (px < ox + ow) && (px + pw > ox) && (py < oy + oh) && (py + ph > oy);
        if (hit) {
            g->alive = false;
            g->player_vy = 0.0f;
        }
    }
}

static void fill_rect(lv_layer_t *layer, float x, float y, float w, float h, uint32_t color)
{
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = lv_color_hex(color);
    rect.bg_opa = LV_OPA_COVER;
    rect.border_width = 0;
    rect.radius = 0;
    lv_area_t a = {
        (int32_t)x,
        (int32_t)y,
        (int32_t)(x + w - 1.0f),
        (int32_t)(y + h - 1.0f),
    };
    lv_draw_rect(layer, &rect, &a);
}

void runner_game_draw(runner_game_t *g)
{
    if (!g || !g->canvas) {
        return;
    }

    lv_canvas_fill_bg(g->canvas, lv_color_hex(0x0B1220), LV_OPA_COVER);

    lv_layer_t layer;
    lv_canvas_init_layer(g->canvas, &layer);

    /* Ground line */
    fill_rect(&layer, 0, g->ground_y, (float)g->width, 3.0f, 0xECF0F1);
    fill_rect(&layer, 0, g->ground_y + 3.0f, (float)g->width, (float)g->height - g->ground_y, 0x1B2838);

    /* Moving ground dashes */
    float dash_off = fmodf(g->scroll_x, 40.0f);
    for (float x = -dash_off; x < (float)g->width; x += 40.0f) {
        fill_rect(&layer, x, g->ground_y + 8.0f, 18.0f, 2.0f, 0x5D6D7E);
    }

    /* Obstacles */
    for (int i = 0; i < MAX_OBSTACLES; i++) {
        if (!g->obstacles[i].active) {
            continue;
        }
        float ox = g->obstacles[i].x;
        float oy = g->ground_y - g->obstacles[i].h;
        fill_rect(&layer, ox, oy, g->obstacles[i].w, g->obstacles[i].h, 0xE74C3C);
        fill_rect(&layer, ox + 2.0f, oy + 2.0f, g->obstacles[i].w - 4.0f, 3.0f, 0xF5B7B1);
    }

    /* Player square */
    uint32_t pcol = g->alive ? 0x3498DB : 0x7F8C8D;
    fill_rect(&layer, PLAYER_X, g->player_y, PLAYER_SIZE, PLAYER_SIZE, pcol);
    fill_rect(&layer, PLAYER_X + 3.0f, g->player_y + 3.0f, 5.0f, 5.0f, 0xAED6F1);

    /* HUD text */
    char line[48];
    snprintf(line, sizeof(line), "SCORE %d   BEST %d", g->score, g->best);

    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.color = lv_color_hex(0xECF0F1);
    dsc.font = &lv_font_montserrat_14;
    dsc.text = line;
    dsc.opa = LV_OPA_COVER;
    lv_area_t area = {8, 8, g->width - 8, 28};
    lv_draw_label(&layer, &dsc, &area);

    const char *hint = g->alive ? "PRESS: jump   HOLD: menu" : "PRESS: retry   HOLD: menu";
    dsc.color = lv_color_hex(0x7F8C8D);
    dsc.text = hint;
    lv_area_t hint_area = {8, 30, g->width - 8, 50};
    lv_draw_label(&layer, &dsc, &hint_area);

    if (!g->alive) {
        dsc.color = lv_color_hex(0xE74C3C);
        dsc.text = "CRASH";
        lv_area_t crash = {g->width / 2 - 30, (int32_t)(g->ground_y / 2), g->width / 2 + 40,
                           (int32_t)(g->ground_y / 2) + 20};
        lv_draw_label(&layer, &dsc, &crash);
    }

    lv_canvas_finish_layer(g->canvas, &layer);
}
