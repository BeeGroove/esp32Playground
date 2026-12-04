#include "liquid_sim.h"

#include <math.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"

static const char *TAG = "liquid";

#define PS LIQUID_PARTICLE_SIZE
#define CELL LIQUID_CELL
#define SOLVER_ITERS 6

static void *spiram_or_internal(size_t bytes)
{
    void *p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) {
        p = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    return p;
}

static void seed_start(liquid_sim_t *s)
{
    s->count = LIQUID_PARTICLE_COUNT;
    int cols = 10;
    float start_x = ((float)s->width - (float)cols * (float)PS) * 0.5f;
    float start_y = (float)s->height * 0.25f;
    for (int i = 0; i < LIQUID_PARTICLE_COUNT; i++) {
        liquid_particle_t *p = &s->particles[i];
        int col = i % cols;
        int row = i / cols;
        p->x = start_x + (float)col * (float)PS;
        p->y = start_y + (float)row * (float)PS;
        p->vx = ((int)(esp_random() % 41) - 20) * 0.3f;
        p->vy = ((int)(esp_random() % 41) - 20) * 0.3f;
    }
}

esp_err_t liquid_sim_create(liquid_sim_t *s, lv_obj_t *parent, uint16_t w, uint16_t h)
{
    memset(s, 0, sizeof(*s));
    s->width = w;
    s->height = h;
    s->grid_w = (w + CELL - 1) / CELL;
    s->grid_h = (h + CELL - 1) / CELL;

    size_t buf_size = LV_CANVAS_BUF_SIZE(w, h, 16, LV_DRAW_BUF_STRIDE_ALIGN);
    s->buf = spiram_or_internal(buf_size);
    if (!s->buf) {
        ESP_LOGE(TAG, "canvas alloc failed");
        return ESP_ERR_NO_MEM;
    }

    s->particles = spiram_or_internal(sizeof(liquid_particle_t) * LIQUID_PARTICLE_COUNT);
    s->grid_head = spiram_or_internal(sizeof(int16_t) * (size_t)s->grid_w * (size_t)s->grid_h);
    s->grid_next = spiram_or_internal(sizeof(int16_t) * LIQUID_PARTICLE_COUNT);
    if (!s->particles || !s->grid_head || !s->grid_next) {
        liquid_sim_destroy(s);
        ESP_LOGE(TAG, "particles/grid alloc failed");
        return ESP_ERR_NO_MEM;
    }

    s->canvas = lv_canvas_create(parent);
    if (!s->canvas) {
        liquid_sim_destroy(s);
        return ESP_FAIL;
    }
    lv_canvas_set_buffer(s->canvas, s->buf, w, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_remove_flag(s->canvas, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s->canvas, LV_OBJ_FLAG_HIDDEN);

    liquid_sim_reset(s);
    return ESP_OK;
}

void liquid_sim_destroy(liquid_sim_t *s)
{
    if (!s) {
        return;
    }
    if (s->canvas) {
        lv_obj_delete(s->canvas);
        s->canvas = NULL;
    }
    if (s->grid_head) {
        heap_caps_free(s->grid_head);
        s->grid_head = NULL;
    }
    if (s->grid_next) {
        heap_caps_free(s->grid_next);
        s->grid_next = NULL;
    }
    if (s->particles) {
        heap_caps_free(s->particles);
        s->particles = NULL;
    }
    if (s->buf) {
        heap_caps_free(s->buf);
        s->buf = NULL;
    }
}

void liquid_sim_reset(liquid_sim_t *s)
{
    seed_start(s);
}

static void rebuild_grid(liquid_sim_t *s)
{
    int cells = s->grid_w * s->grid_h;
    for (int i = 0; i < cells; i++) {
        s->grid_head[i] = -1;
    }
    float half = (float)PS * 0.5f;
    for (int i = 0; i < s->count; i++) {
        int cx = (int)((s->particles[i].x + half) / CELL);
        int cy = (int)((s->particles[i].y + half) / CELL);
        if (cx < 0) {
            cx = 0;
        }
        if (cy < 0) {
            cy = 0;
        }
        if (cx >= s->grid_w) {
            cx = s->grid_w - 1;
        }
        if (cy >= s->grid_h) {
            cy = s->grid_h - 1;
        }
        int cell = cy * s->grid_w + cx;
        s->grid_next[i] = s->grid_head[cell];
        s->grid_head[cell] = (int16_t)i;
    }
}

/** Separate overlapping 10x10 axis-aligned squares (position-based). */
static void resolve_pair(liquid_particle_t *a, liquid_particle_t *b, int ia, int ib)
{
    float dx = b->x - a->x;
    float dy = b->y - a->y;
    float ox = (float)PS - fabsf(dx);
    float oy = (float)PS - fabsf(dy);
    if (ox <= 0.0f || oy <= 0.0f) {
        return;
    }

    if (ox < oy) {
        float push = ox * 0.5f;
        if (fabsf(dx) < 1e-4f) {
            push = (ia < ib) ? push : -push;
        } else if (dx < 0.0f) {
            push = -push;
        }
        a->x -= push;
        b->x += push;
        float avg = 0.5f * (a->vx + b->vx);
        a->vx = avg;
        b->vx = avg;
    } else {
        float push = oy * 0.5f;
        if (fabsf(dy) < 1e-4f) {
            push = (ia < ib) ? push : -push;
        } else if (dy < 0.0f) {
            push = -push;
        }
        a->y -= push;
        b->y += push;
        float avg = 0.5f * (a->vy + b->vy);
        a->vy = avg;
        b->vy = avg;
    }
}

static void clamp_particle(liquid_particle_t *p, float max_x, float max_y)
{
    if (p->x < 0.0f) {
        p->x = 0.0f;
        if (p->vx < 0.0f) {
            p->vx = -p->vx * 0.25f;
        }
    } else if (p->x > max_x) {
        p->x = max_x;
        if (p->vx > 0.0f) {
            p->vx = -p->vx * 0.25f;
        }
    }
    if (p->y < 0.0f) {
        p->y = 0.0f;
        if (p->vy < 0.0f) {
            p->vy = -p->vy * 0.25f;
        }
    } else if (p->y > max_y) {
        p->y = max_y;
        if (p->vy > 0.0f) {
            p->vy = -p->vy * 0.25f;
        }
    }
}

void liquid_sim_update(liquid_sim_t *s, float ax, float ay, float az, float dt_s)
{
    float gscale = 110.0f;
    float gx = -ay * gscale;
    float gy = ax * gscale;
    (void)az;

    float damp = 0.985f;
    float max_v = 380.0f;
    float max_x = (float)s->width - (float)PS;
    float max_y = (float)s->height - (float)PS;

    for (int i = 0; i < s->count; i++) {
        liquid_particle_t *p = &s->particles[i];
        p->vx += gx * dt_s;
        p->vy += gy * dt_s;
        p->vx *= damp;
        p->vy *= damp;
        if (p->vx > max_v) {
            p->vx = max_v;
        }
        if (p->vx < -max_v) {
            p->vx = -max_v;
        }
        if (p->vy > max_v) {
            p->vy = max_v;
        }
        if (p->vy < -max_v) {
            p->vy = -max_v;
        }
        p->x += p->vx * dt_s;
        p->y += p->vy * dt_s;
        clamp_particle(p, max_x, max_y);
    }

    for (int iter = 0; iter < SOLVER_ITERS; iter++) {
        rebuild_grid(s);
        for (int i = 0; i < s->count; i++) {
            liquid_particle_t *a = &s->particles[i];
            float half = (float)PS * 0.5f;
            int cx = (int)((a->x + half) / CELL);
            int cy = (int)((a->y + half) / CELL);
            for (int oy = -1; oy <= 1; oy++) {
                for (int ox = -1; ox <= 1; ox++) {
                    int gx2 = cx + ox;
                    int gy2 = cy + oy;
                    if (gx2 < 0 || gy2 < 0 || gx2 >= s->grid_w || gy2 >= s->grid_h) {
                        continue;
                    }
                    int j = s->grid_head[gy2 * s->grid_w + gx2];
                    while (j >= 0) {
                        if (j > i) {
                            resolve_pair(a, &s->particles[j], i, j);
                        }
                        j = s->grid_next[j];
                    }
                }
            }
        }
        for (int i = 0; i < s->count; i++) {
            clamp_particle(&s->particles[i], max_x, max_y);
        }
    }
}

static void fill_sq(uint16_t *fb, int stride, int w, int h, int x, int y, uint16_t c)
{
    for (int dy = 0; dy < PS; dy++) {
        int yy = y + dy;
        if ((unsigned)yy >= (unsigned)h) {
            continue;
        }
        uint16_t *row = fb + yy * stride + x;
        for (int dx = 0; dx < PS; dx++) {
            if ((unsigned)(x + dx) < (unsigned)w) {
                row[dx] = c;
            }
        }
    }
}

void liquid_sim_draw(liquid_sim_t *s)
{
    if (!s || !s->canvas || !s->buf) {
        return;
    }

    int stride = (int)lv_draw_buf_width_to_stride(s->width, LV_COLOR_FORMAT_RGB565) / 2;
    uint16_t *fb = (uint16_t *)s->buf;
    uint16_t bg = 0x0845;
    for (int y = 0; y < s->height; y++) {
        uint16_t *row = fb + y * stride;
        for (int x = 0; x < s->width; x++) {
            row[x] = bg;
        }
    }

    for (int i = 0; i < s->count; i++) {
        liquid_particle_t *p = &s->particles[i];
        float speed = fabsf(p->vx) + fabsf(p->vy);
        uint16_t color;
        if (speed > 120.0f) {
            color = 0x7FFF;
        } else if (speed > 40.0f) {
            color = 0x3E7F;
        } else {
            color = 0x1C5A;
        }
        fill_sq(fb, stride, s->width, s->height, (int)p->x, (int)p->y, color);
    }

    lv_obj_invalidate(s->canvas);
}
