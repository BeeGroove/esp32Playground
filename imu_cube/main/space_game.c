#include "space_game.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"

static const char *TAG = "space";

#define SHIP_W        22.0f
#define SHIP_H        16.0f
#define BULLET_W      3.0f
#define BULLET_H      8.0f
#define BULLET_SPEED  380.0f
#define FIRE_PERIOD   0.22f
#define FIRE_PERIOD_MIN 0.10f
#define ENEMY_W       18.0f
#define ENEMY_H       14.0f
#define MAX_BULLETS   16
#define MAX_ENEMIES   10

esp_err_t space_game_create(space_game_t *g, lv_obj_t *parent, uint16_t w, uint16_t h)
{
    memset(g, 0, sizeof(*g));
    g->width = w;
    g->height = h;

    size_t buf_size = LV_CANVAS_BUF_SIZE(w, h, 16, LV_DRAW_BUF_STRIDE_ALIGN);
    g->buf = heap_caps_malloc(buf_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!g->buf) {
        g->buf = heap_caps_malloc(buf_size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    if (!g->buf) {
        ESP_LOGE(TAG, "alloc failed");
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

    space_game_reset(g);
    return ESP_OK;
}

void space_game_destroy(space_game_t *g)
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

void space_game_reset(space_game_t *g)
{
    g->ship_x = (float)g->width * 0.5f - SHIP_W * 0.5f;
    g->fire_timer = 0.0f;
    g->spawn_timer = 0.9f;
    g->elapsed_s = 0.0f;
    g->difficulty = 1.0f;
    g->score = 0;
    g->alive = true;
    for (int i = 0; i < MAX_BULLETS; i++) {
        g->bullets[i].active = false;
    }
    for (int i = 0; i < MAX_ENEMIES; i++) {
        g->enemies[i].active = false;
    }
}

static void fire_bullet(space_game_t *g)
{
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (g->bullets[i].active) {
            continue;
        }
        g->bullets[i].active = true;
        g->bullets[i].x = g->ship_x + SHIP_W * 0.5f - BULLET_W * 0.5f;
        g->bullets[i].y = (float)g->height - 40.0f - SHIP_H;
        return;
    }
}

static void spawn_enemy(space_game_t *g)
{
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (g->enemies[i].active) {
            continue;
        }
        uint32_t r = esp_random();
        float margin = 10.0f;
        g->enemies[i].active = true;
        g->enemies[i].x = margin + (float)(r % (uint32_t)(g->width - (int)ENEMY_W - 2 * (int)margin));
        g->enemies[i].y = -ENEMY_H;
        g->enemies[i].vy = (50.0f + (float)(r % 40)) * g->difficulty;
        return;
    }
}

static bool aabb(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh)
{
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

void space_game_update(space_game_t *g, float roll_deg, float dt_s)
{
    if (!g->alive) {
        return;
    }

    /* Steer with roll: positive roll → right. */
    float steer = roll_deg;
    if (steer > 35.0f) {
        steer = 35.0f;
    }
    if (steer < -35.0f) {
        steer = -35.0f;
    }
    float speed = steer * 7.5f;
    g->ship_x += speed * dt_s;
    if (g->ship_x < 4.0f) {
        g->ship_x = 4.0f;
    }
    if (g->ship_x > (float)g->width - SHIP_W - 4.0f) {
        g->ship_x = (float)g->width - SHIP_W - 4.0f;
    }

    float ship_y = (float)g->height - 36.0f - SHIP_H;

    g->elapsed_s += dt_s;
    g->difficulty = 1.0f + g->elapsed_s * 0.085f + (float)g->score * 0.04f;
    if (g->difficulty > 4.5f) {
        g->difficulty = 4.5f;
    }

    float fire_period = FIRE_PERIOD - g->elapsed_s * 0.008f;
    if (fire_period < FIRE_PERIOD_MIN) {
        fire_period = FIRE_PERIOD_MIN;
    }

    g->fire_timer -= dt_s;
    if (g->fire_timer <= 0.0f) {
        fire_bullet(g);
        g->fire_timer = fire_period;
    }

    g->spawn_timer -= dt_s;
    if (g->spawn_timer <= 0.0f) {
        spawn_enemy(g);
        /* Chance of a second spawn at higher difficulty. */
        if (g->difficulty > 2.0f && (esp_random() % 100) < (int)(g->difficulty * 12.0f)) {
            spawn_enemy(g);
        }
        float gap = 1.15f / g->difficulty + (float)(esp_random() % 40) / 100.0f;
        if (gap < 0.28f) {
            gap = 0.28f;
        }
        g->spawn_timer = gap;
    }

    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!g->bullets[i].active) {
            continue;
        }
        g->bullets[i].y -= BULLET_SPEED * dt_s;
        if (g->bullets[i].y < -BULLET_H) {
            g->bullets[i].active = false;
        }
    }

    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!g->enemies[i].active) {
            continue;
        }
        g->enemies[i].y += g->enemies[i].vy * dt_s;
        if (g->enemies[i].y > (float)g->height) {
            g->enemies[i].active = false;
            continue;
        }

        if (aabb(g->ship_x, ship_y, SHIP_W, SHIP_H,
                 g->enemies[i].x, g->enemies[i].y, ENEMY_W, ENEMY_H)) {
            g->alive = false;
        }

        for (int b = 0; b < MAX_BULLETS; b++) {
            if (!g->bullets[b].active) {
                continue;
            }
            if (aabb(g->bullets[b].x, g->bullets[b].y, BULLET_W, BULLET_H,
                     g->enemies[i].x, g->enemies[i].y, ENEMY_W, ENEMY_H)) {
                g->bullets[b].active = false;
                g->enemies[i].active = false;
                g->score += 1;
                if (g->score > g->best) {
                    g->best = g->score;
                }
                break;
            }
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
    lv_area_t a = {(int32_t)x, (int32_t)y, (int32_t)(x + w - 1), (int32_t)(y + h - 1)};
    lv_draw_rect(layer, &rect, &a);
}

void space_game_draw(space_game_t *g)
{
    if (!g || !g->canvas) {
        return;
    }

    lv_canvas_fill_bg(g->canvas, lv_color_hex(0x050810), LV_OPA_COVER);
    lv_layer_t layer;
    lv_canvas_init_layer(g->canvas, &layer);

    /* Stars */
    for (int i = 0; i < 40; i++) {
        int x = (i * 97 + g->score * 3) % g->width;
        int y = (i * 53) % g->height;
        fill_rect(&layer, (float)x, (float)y, 2, 2, 0x2C3E50);
    }

    float ship_y = (float)g->height - 36.0f - SHIP_H;
    /* Ship triangle-ish blocks */
    fill_rect(&layer, g->ship_x, ship_y + 6.0f, SHIP_W, SHIP_H - 6.0f, 0x3498DB);
    fill_rect(&layer, g->ship_x + 6.0f, ship_y, SHIP_W - 12.0f, 8.0f, 0x5DADE2);
    fill_rect(&layer, g->ship_x + SHIP_W * 0.5f - 2.0f, ship_y - 4.0f, 4.0f, 6.0f, 0xF1C40F);

    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!g->bullets[i].active) {
            continue;
        }
        fill_rect(&layer, g->bullets[i].x, g->bullets[i].y, BULLET_W, BULLET_H, 0xF4D03F);
    }

    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!g->enemies[i].active) {
            continue;
        }
        fill_rect(&layer, g->enemies[i].x, g->enemies[i].y, ENEMY_W, ENEMY_H, 0xE74C3C);
        fill_rect(&layer, g->enemies[i].x + 3.0f, g->enemies[i].y + 3.0f, ENEMY_W - 6.0f, 4.0f, 0xF5B7B1);
    }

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

    dsc.color = lv_color_hex(0x7F8C8D);
    dsc.text = "tilt: move   auto-fire   HOLD: menu";
    lv_area_t hint = {8, 30, g->width - 8, 50};
    lv_draw_label(&layer, &dsc, &hint);

    if (!g->alive) {
        dsc.color = lv_color_hex(0xE74C3C);
        dsc.text = "DESTROYED  tap: retry";
        lv_area_t crash = {40, g->height / 2 - 10, g->width - 40, g->height / 2 + 16};
        lv_draw_label(&layer, &dsc, &crash);
    }

    lv_canvas_finish_layer(g->canvas, &layer);
}
