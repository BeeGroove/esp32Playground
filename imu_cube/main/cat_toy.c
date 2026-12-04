#include "cat_toy.h"

#include <math.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

enum {
    REACT_NONE = 0,
    REACT_BOOP,
    REACT_PET,
    REACT_BOW,
    REACT_SMILE,
    REACT_DIZZY,
    REACT_TIPPY,
    REACT_UPSIDE,
    REACT_LOVE,
};

static const char *TAG = "cat";

static void spawn_heart(cat_toy_t *c, float x, float y)
{
    for (int i = 0; i < CAT_HEART_MAX; i++) {
        if (!c->hearts[i].active) {
            c->hearts[i].active = true;
            c->hearts[i].x = x + ((int)(esp_random() % 17) - 8);
            c->hearts[i].y = y;
            c->hearts[i].vy = -35.0f - (float)(esp_random() % 25);
            c->hearts[i].life = 0.9f + (float)(esp_random() % 40) * 0.01f;
            return;
        }
    }
}

esp_err_t cat_toy_create(cat_toy_t *c, lv_obj_t *parent, uint16_t w, uint16_t h)
{
    memset(c, 0, sizeof(*c));
    c->width = w;
    c->height = h;

    size_t buf_size = LV_CANVAS_BUF_SIZE(w, h, 16, LV_DRAW_BUF_STRIDE_ALIGN);
    c->buf = heap_caps_malloc(buf_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!c->buf) {
        c->buf = heap_caps_malloc(buf_size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    if (!c->buf) {
        ESP_LOGE(TAG, "alloc failed");
        return ESP_ERR_NO_MEM;
    }

    c->canvas = lv_canvas_create(parent);
    if (!c->canvas) {
        heap_caps_free(c->buf);
        c->buf = NULL;
        return ESP_FAIL;
    }
    lv_canvas_set_buffer(c->canvas, c->buf, w, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_remove_flag(c->canvas, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(c->canvas, LV_OBJ_FLAG_HIDDEN);

    cat_toy_reset(c);
    return ESP_OK;
}

void cat_toy_destroy(cat_toy_t *c)
{
    if (!c) {
        return;
    }
    if (c->canvas) {
        lv_obj_delete(c->canvas);
        c->canvas = NULL;
    }
    if (c->buf) {
        heap_caps_free(c->buf);
        c->buf = NULL;
    }
}

void cat_toy_reset(cat_toy_t *c)
{
    c->time_s = 0.0f;
    c->eye_x = 0.0f;
    c->eye_y = 0.0f;
    c->lean = 0.0f;
    c->mood = 0.2f;
    c->reaction_t = 0.0f;
    c->reaction = REACT_NONE;
    c->blink_phase = 0;
    c->shake_energy = 0.0f;
    c->pets = 0;
    c->touched = false;
    c->touch_prev = false;
    c->swipe_dist = 0.0f;
    c->upside_down = false;
    memset(c->hearts, 0, sizeof(c->hearts));
}

static void trigger(cat_toy_t *c, int react, float seconds)
{
    c->reaction = react;
    c->reaction_t = seconds;
}

void cat_toy_update(cat_toy_t *c,
                    float roll_deg, float pitch_deg,
                    float gx, float gy, float gz,
                    bool touch_down, float touch_x, float touch_y,
                    bool boop, float dt_s)
{
    c->time_s += dt_s;
    if (c->reaction_t > 0.0f) {
        c->reaction_t -= dt_s;
        if (c->reaction_t <= 0.0f) {
            c->reaction = REACT_NONE;
        }
    }

    for (int i = 0; i < CAT_HEART_MAX; i++) {
        if (!c->hearts[i].active) {
            continue;
        }
        c->hearts[i].life -= dt_s;
        c->hearts[i].y += c->hearts[i].vy * dt_s;
        c->hearts[i].x += sinf(c->time_s * 6.0f + (float)i) * 12.0f * dt_s;
        if (c->hearts[i].life <= 0.0f) {
            c->hearts[i].active = false;
        }
    }

    float steer = roll_deg;
    if (steer > 90.0f) {
        steer -= 180.0f;
    } else if (steer < -90.0f) {
        steer += 180.0f;
    }
    float tip = pitch_deg;
    if (tip > 90.0f) {
        tip -= 180.0f;
    } else if (tip < -90.0f) {
        tip += 180.0f;
    }

    c->upside_down = fabsf(tip) > 55.0f;

    float target_eye_x = steer / 25.0f;
    float target_eye_y = -tip / 30.0f;
    if (target_eye_x > 1.0f) {
        target_eye_x = 1.0f;
    }
    if (target_eye_x < -1.0f) {
        target_eye_x = -1.0f;
    }
    if (target_eye_y > 1.0f) {
        target_eye_y = 1.0f;
    }
    if (target_eye_y < -1.0f) {
        target_eye_y = -1.0f;
    }
    c->eye_x += (target_eye_x - c->eye_x) * 0.25f;
    c->eye_y += (target_eye_y - c->eye_y) * 0.25f;
    c->lean += (steer / 40.0f - c->lean) * 0.2f;

    float gmag = fabsf(gx) + fabsf(gy) + fabsf(gz);
    c->shake_energy = c->shake_energy * 0.90f + gmag * 0.02f;
    if (c->shake_energy > 18.0f && c->reaction != REACT_DIZZY) {
        trigger(c, REACT_DIZZY, 1.6f);
        c->shake_energy = 0.0f;
    }

    if (c->upside_down) {
        if (c->reaction != REACT_UPSIDE) {
            trigger(c, REACT_UPSIDE, 99.0f);
        }
    } else if (c->reaction == REACT_UPSIDE) {
        c->reaction = REACT_NONE;
        c->reaction_t = 0.0f;
    } else if (fabsf(steer) > 28.0f && c->reaction == REACT_NONE) {
        if ((esp_random() % 40) == 0) {
            trigger(c, REACT_TIPPY, 0.9f);
        }
    }

    if ((int)(c->time_s * 2.0f) % 17 == 0) {
        c->blink_phase = 4;
    }
    if (c->blink_phase > 0) {
        c->blink_phase--;
    }

    float cx = (float)c->width * 0.5f + c->lean * 18.0f;
    float cy = (float)c->height * 0.42f;

    if (touch_down) {
        c->touched = true;
        c->touch_x = touch_x;
        c->touch_y = touch_y;

        if (c->touch_prev) {
            float dx = touch_x - c->touch_prev_x;
            float dy = touch_y - c->touch_prev_y;
            float step = sqrtf(dx * dx + dy * dy);
            /* Gentle swipe: moving, but not a flick. */
            if (step > 2.0f && step < 28.0f) {
                c->swipe_dist += step;
                if (c->swipe_dist > 14.0f) {
                    spawn_heart(c, touch_x, touch_y);
                    c->swipe_dist = 0.0f;
                    c->mood += 0.05f;
                    c->pets++;
                }
            }
        } else {
            c->swipe_dist = 0.0f;
        }
        c->touch_prev = true;
        c->touch_prev_x = touch_x;
        c->touch_prev_y = touch_y;
    } else {
        /* Tap on release if almost no swipe. */
        if (c->touch_prev && c->swipe_dist < 10.0f) {
            float dx = c->touch_x - cx;
            float dy = c->touch_y - cy;

            if (dx < -20.0f && dy < -35.0f) {
                trigger(c, REACT_BOW, 1.4f);
                c->mood -= 0.2f;
            } else if (fabsf(dx) < 28.0f && fabsf(dy) < 28.0f) {
                trigger(c, REACT_BOOP, 1.1f);
                c->mood += 0.15f;
                c->pets++;
            } else if (dy > 50.0f) {
                trigger(c, REACT_SMILE, 1.4f);
                c->mood += 0.2f;
                c->pets++;
            } else {
                trigger(c, REACT_PET, 1.0f);
                c->mood += 0.2f;
                c->pets++;
            }

            if (c->pets >= 12 && c->reaction != REACT_LOVE) {
                trigger(c, REACT_LOVE, 2.0f);
                c->pets = 0;
            }
        }
        c->touched = false;
        c->touch_prev = false;
        c->swipe_dist = 0.0f;
    }

    if (boop) {
        trigger(c, REACT_BOOP, 1.1f);
        c->mood += 0.15f;
        c->pets++;
    }

    if (c->mood > 1.0f) {
        c->mood = 1.0f;
    }
    if (c->mood < -1.0f) {
        c->mood = -1.0f;
    }
    c->mood *= 0.999f;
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

static void fill_circle(lv_layer_t *layer, float cx, float cy, float r, uint32_t color)
{
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = lv_color_hex(color);
    rect.bg_opa = LV_OPA_COVER;
    rect.border_width = 0;
    rect.radius = LV_RADIUS_CIRCLE;
    lv_area_t a = {(int32_t)(cx - r), (int32_t)(cy - r), (int32_t)(cx + r), (int32_t)(cy + r)};
    lv_draw_rect(layer, &rect, &a);
}

static void draw_heart(lv_layer_t *layer, float x, float y, float s, uint32_t color)
{
    fill_circle(layer, x - s * 0.35f, y - s * 0.15f, s * 0.45f, color);
    fill_circle(layer, x + s * 0.35f, y - s * 0.15f, s * 0.45f, color);
    /* Pointy bottom via overlapping circles / small rect stack */
    fill_circle(layer, x, y + s * 0.25f, s * 0.55f, color);
}

void cat_toy_draw(cat_toy_t *c)
{
    if (!c || !c->canvas) {
        return;
    }

    lv_canvas_fill_bg(c->canvas, lv_color_hex(0xFFF5FB), LV_OPA_COVER);
    lv_layer_t layer;
    lv_canvas_init_layer(c->canvas, &layer);

    float cx = (float)c->width * 0.5f + c->lean * 22.0f;
    float cy = (float)c->height * 0.40f;
    if (c->reaction == REACT_DIZZY) {
        cx += sinf(c->time_s * 20.0f) * 10.0f;
        cy += cosf(c->time_s * 17.0f) * 6.0f;
    }
    if (c->reaction == REACT_SMILE) {
        cx += sinf(c->time_s * 18.0f) * 2.0f;
    }
    if (c->reaction == REACT_UPSIDE || c->upside_down) {
        cy += 20.0f;
    }

    float head_r = 78.0f;
    fill_circle(&layer, cx - 58.0f, cy - 58.0f, 28.0f, 0xFFFFFF);
    fill_circle(&layer, cx + 58.0f, cy - 58.0f, 28.0f, 0xFFFFFF);
    fill_circle(&layer, cx - 58.0f, cy - 58.0f, 14.0f, 0xFFB6C8);
    fill_circle(&layer, cx + 58.0f, cy - 58.0f, 14.0f, 0xFFB6C8);

    fill_circle(&layer, cx, cy, head_r, 0xFFFFFF);

    float bow_x = cx - 52.0f;
    float bow_y = cy - 70.0f;
    if (c->reaction == REACT_BOW) {
        bow_x += sinf(c->time_s * 30.0f) * 5.0f;
    }
    fill_circle(&layer, bow_x - 14.0f, bow_y, 14.0f, 0xFF5A8A);
    fill_circle(&layer, bow_x + 14.0f, bow_y, 14.0f, 0xFF5A8A);
    fill_circle(&layer, bow_x, bow_y, 10.0f, 0xFF2E6B);

    uint32_t blush = (c->mood > 0.3f || c->reaction == REACT_PET || c->reaction == REACT_LOVE ||
                      c->reaction == REACT_SMILE)
                         ? 0xFF9BB8
                         : 0xFFD6E3;
    if (c->upside_down || c->reaction == REACT_UPSIDE) {
        blush = 0xB8D4FF; /* cold / sad blush */
    }
    fill_circle(&layer, cx - 42.0f, cy + 18.0f, 12.0f, blush);
    fill_circle(&layer, cx + 42.0f, cy + 18.0f, 12.0f, blush);

    float ex = c->eye_x * 10.0f;
    float ey = c->eye_y * 8.0f;
    if (c->reaction == REACT_DIZZY) {
        ex = cosf(c->time_s * 12.0f) * 8.0f;
        ey = sinf(c->time_s * 12.0f) * 8.0f;
    }

    bool crying = c->upside_down || c->reaction == REACT_UPSIDE;
    bool blink = c->blink_phase > 0 || c->reaction == REACT_BOOP;

    if (crying) {
        /* Sad crescent eyes */
        fill_circle(&layer, cx - 26.0f, cy - 4.0f, 11.0f, 0x222222);
        fill_circle(&layer, cx + 26.0f, cy - 4.0f, 11.0f, 0x222222);
        fill_circle(&layer, cx - 26.0f, cy - 8.0f, 11.0f, 0xFFFFFF);
        fill_circle(&layer, cx + 26.0f, cy - 8.0f, 11.0f, 0xFFFFFF);
        /* Tears */
        float tear = fmodf(c->time_s * 40.0f, 30.0f);
        fill_circle(&layer, cx - 30.0f, cy + 10.0f + tear * 0.4f, 4.0f, 0x5DADE2);
        fill_circle(&layer, cx + 30.0f, cy + 14.0f + tear * 0.5f, 4.0f, 0x5DADE2);
        fill_circle(&layer, cx - 26.0f, cy + 28.0f + tear * 0.3f, 3.0f, 0x85C1E9);
        fill_circle(&layer, cx + 34.0f, cy + 34.0f + tear * 0.35f, 3.0f, 0x85C1E9);
    } else if (blink) {
        fill_rect(&layer, cx - 34.0f, cy - 8.0f, 22.0f, 4.0f, 0x222222);
        fill_rect(&layer, cx + 12.0f, cy - 8.0f, 22.0f, 4.0f, 0x222222);
    } else if (c->reaction == REACT_LOVE) {
        draw_heart(&layer, cx - 26.0f + ex, cy - 6.0f + ey, 10.0f, 0xFF2E6B);
        draw_heart(&layer, cx + 26.0f + ex, cy - 6.0f + ey, 10.0f, 0xFF2E6B);
    } else if (c->reaction == REACT_SMILE) {
        /* Happy closed ^.^ eyes */
        fill_rect(&layer, cx - 34.0f, cy - 6.0f, 8.0f, 3.0f, 0x222222);
        fill_rect(&layer, cx - 26.0f, cy - 10.0f, 8.0f, 3.0f, 0x222222);
        fill_rect(&layer, cx + 18.0f, cy - 10.0f, 8.0f, 3.0f, 0x222222);
        fill_rect(&layer, cx + 26.0f, cy - 6.0f, 8.0f, 3.0f, 0x222222);
    } else {
        fill_circle(&layer, cx - 26.0f, cy - 6.0f, 11.0f, 0x222222);
        fill_circle(&layer, cx + 26.0f, cy - 6.0f, 11.0f, 0x222222);
        fill_circle(&layer, cx - 26.0f + ex, cy - 8.0f + ey, 4.0f, 0xFFFFFF);
        fill_circle(&layer, cx + 26.0f + ex, cy - 8.0f + ey, 4.0f, 0xFFFFFF);
    }

    if (c->reaction == REACT_BOW) {
        fill_rect(&layer, cx - 40.0f, cy - 28.0f, 24.0f, 4.0f, 0x222222);
        fill_rect(&layer, cx + 16.0f, cy - 28.0f, 24.0f, 4.0f, 0x222222);
    }

    fill_circle(&layer, cx, cy + 10.0f, 7.0f, 0xF4D03F);
    if (c->reaction == REACT_BOOP) {
        fill_circle(&layer, cx, cy + 10.0f, 10.0f, 0xF7DC6F);
    }

    fill_rect(&layer, cx - 70.0f, cy + 8.0f, 28.0f, 2.0f, 0x555555);
    fill_rect(&layer, cx - 70.0f, cy + 16.0f, 28.0f, 2.0f, 0x555555);
    fill_rect(&layer, cx + 42.0f, cy + 8.0f, 28.0f, 2.0f, 0x555555);
    fill_rect(&layer, cx + 42.0f, cy + 16.0f, 28.0f, 2.0f, 0x555555);

    /* Mouth */
    if (crying) {
        /* Upside-down sad mouth */
        fill_circle(&layer, cx, cy + 34.0f, 10.0f, 0x222222);
        fill_circle(&layer, cx, cy + 38.0f, 10.0f, 0xFFFFFF);
    } else if (c->reaction == REACT_SMILE) {
        /* Big grin */
        fill_circle(&layer, cx, cy + 30.0f, 14.0f, 0x222222);
        fill_circle(&layer, cx, cy + 26.0f, 14.0f, 0xFFFFFF);
        fill_circle(&layer, cx, cy + 32.0f, 6.0f, 0xFF6B8A);
    } else if (c->reaction == REACT_DIZZY) {
        fill_circle(&layer, cx, cy + 28.0f, 10.0f, 0x222222);
        fill_circle(&layer, cx, cy + 26.0f, 6.0f, 0xFF6B8A);
    } else if (c->mood > 0.4f || c->reaction == REACT_PET || c->reaction == REACT_LOVE) {
        fill_rect(&layer, cx - 10.0f, cy + 24.0f, 8.0f, 3.0f, 0x222222);
        fill_rect(&layer, cx + 2.0f, cy + 24.0f, 8.0f, 3.0f, 0x222222);
    } else {
        fill_rect(&layer, cx - 8.0f, cy + 26.0f, 16.0f, 3.0f, 0x222222);
    }

    fill_circle(&layer, cx, cy + 110.0f, 70.0f, 0xFFFFFF);
    fill_circle(&layer, cx, cy + 100.0f, 28.0f, 0xFFE4EE);

    fill_circle(&layer, cx - 40.0f, cy + 150.0f, 16.0f, 0xFFFFFF);
    fill_circle(&layer, cx + 40.0f, cy + 150.0f, 16.0f, 0xFFFFFF);
    fill_circle(&layer, cx - 40.0f, cy + 152.0f, 6.0f, 0xFFB6C8);
    fill_circle(&layer, cx + 40.0f, cy + 152.0f, 6.0f, 0xFFB6C8);

    if (c->reaction == REACT_LOVE || c->reaction == REACT_PET) {
        for (int i = 0; i < 5; i++) {
            float hx = cx - 60.0f + i * 30.0f + sinf(c->time_s * 3.0f + i) * 8.0f;
            float hy = cy - 100.0f - fmodf(c->time_s * 40.0f + i * 20.0f, 80.0f);
            draw_heart(&layer, hx, hy, 7.0f, 0xFF5A8A);
        }
    }

    /* Swipe hearts (bright red) */
    for (int i = 0; i < CAT_HEART_MAX; i++) {
        if (c->hearts[i].active) {
            float s = 6.0f + c->hearts[i].life * 4.0f;
            draw_heart(&layer, c->hearts[i].x, c->hearts[i].y, s, 0xE01010);
        }
    }

    if (c->touched) {
        fill_circle(&layer, c->touch_x, c->touch_y, 8.0f, 0xFFD700);
        fill_circle(&layer, c->touch_x, c->touch_y, 3.0f, 0xFFFFFF);
    }

    lv_canvas_finish_layer(c->canvas, &layer);
}
