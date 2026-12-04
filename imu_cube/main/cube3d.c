#include "cube3d.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const char *TAG = "cube3d";

static const vec3_t VERTICES[8] = {
    {-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1},
    {-1, -1,  1}, {1, -1,  1}, {1, 1,  1}, {-1, 1,  1},
};

static const uint8_t EDGES[12][2] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 0},
    {4, 5}, {5, 6}, {6, 7}, {7, 4},
    {0, 4}, {1, 5}, {2, 6}, {3, 7},
};

static const uint8_t FACES[6][4] = {
    {0, 1, 2, 3},
    {4, 7, 6, 5},
    {0, 4, 5, 1},
    {3, 2, 6, 7},
    {0, 3, 7, 4},
    {1, 5, 6, 2},
};

static const uint32_t FACE_COLORS[6] = {
    0xE74C3C,
    0x3498DB,
    0x2ECC71,
    0xF1C40F,
    0x9B59B6,
    0xE67E22,
};

static float deg2rad(float d)
{
    return d * ((float)M_PI / 180.0f);
}

static vec3_t rotate_vertex(vec3_t v, float roll, float pitch, float yaw)
{
    float cr = cosf(roll), sr = sinf(roll);
    float cp = cosf(pitch), sp = sinf(pitch);
    float cy = cosf(yaw), sy = sinf(yaw);

    float x1 = v.x;
    float y1 = v.y * cr - v.z * sr;
    float z1 = v.y * sr + v.z * cr;

    float x2 = x1 * cp + z1 * sp;
    float y2 = y1;
    float z2 = -x1 * sp + z1 * cp;

    vec3_t out;
    out.x = x2 * cy - y2 * sy;
    out.y = x2 * sy + y2 * cy;
    out.z = z2;
    return out;
}

static point2_t project(const cube3d_t *cube, vec3_t v)
{
    float z = v.z + cube->distance;
    if (z < 0.1f) {
        z = 0.1f;
    }
    float scale = cube->fov_scale / z;
    point2_t p;
    p.x = (int16_t)(cube->width / 2 + v.x * scale * cube->size);
    p.y = (int16_t)(cube->height / 2 - v.y * scale * cube->size);
    return p;
}

esp_err_t cube3d_create(cube3d_t *cube, lv_obj_t *parent, uint16_t w, uint16_t h)
{
    memset(cube, 0, sizeof(*cube));
    cube->width = w;
    cube->height = h;
    cube->size = 0.85f;
    cube->distance = 3.2f;
    cube->fov_scale = (float)((w < h ? w : h) * 0.55f);

    size_t buf_size = LV_CANVAS_BUF_SIZE(w, h, 16, LV_DRAW_BUF_STRIDE_ALIGN);
    cube->buf = heap_caps_malloc(buf_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!cube->buf) {
        cube->buf = heap_caps_malloc(buf_size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    if (!cube->buf) {
        ESP_LOGE(TAG, "Failed to allocate canvas buffer (%u bytes)", (unsigned)buf_size);
        return ESP_ERR_NO_MEM;
    }

    cube->canvas = lv_canvas_create(parent);
    if (!cube->canvas) {
        heap_caps_free(cube->buf);
        cube->buf = NULL;
        return ESP_FAIL;
    }

    lv_canvas_set_buffer(cube->canvas, cube->buf, w, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_remove_flag(cube->canvas, LV_OBJ_FLAG_SCROLLABLE);
    lv_canvas_fill_bg(cube->canvas, lv_color_hex(0x101820), LV_OPA_COVER);
    return ESP_OK;
}

void cube3d_destroy(cube3d_t *cube)
{
    if (!cube) {
        return;
    }
    if (cube->canvas) {
        lv_obj_delete(cube->canvas);
        cube->canvas = NULL;
    }
    if (cube->buf) {
        heap_caps_free(cube->buf);
        cube->buf = NULL;
    }
}

typedef struct {
    int face;
    float depth;
} face_sort_t;

static int cmp_face_depth(const void *a, const void *b)
{
    const face_sort_t *fa = a;
    const face_sort_t *fb = b;
    if (fa->depth < fb->depth) {
        return -1;
    }
    if (fa->depth > fb->depth) {
        return 1;
    }
    return 0;
}

void cube3d_draw(cube3d_t *cube, float roll_deg, float pitch_deg, float yaw_deg)
{
    if (!cube || !cube->canvas) {
        return;
    }

    float roll = deg2rad(roll_deg);
    float pitch = deg2rad(pitch_deg);
    float yaw = deg2rad(yaw_deg);

    vec3_t rotated[8];
    point2_t projected[8];
    for (int i = 0; i < 8; i++) {
        rotated[i] = rotate_vertex(VERTICES[i], roll, pitch, yaw);
        projected[i] = project(cube, rotated[i]);
    }

    lv_canvas_fill_bg(cube->canvas, lv_color_hex(0x101820), LV_OPA_COVER);

    face_sort_t order[6];
    for (int f = 0; f < 6; f++) {
        float zsum = 0.0f;
        for (int i = 0; i < 4; i++) {
            zsum += rotated[FACES[f][i]].z;
        }
        order[f].face = f;
        order[f].depth = zsum * 0.25f;
    }
    qsort(order, 6, sizeof(order[0]), cmp_face_depth);

    lv_layer_t layer;
    lv_canvas_init_layer(cube->canvas, &layer);

    for (int i = 0; i < 6; i++) {
        int f = order[i].face;
        vec3_t a = rotated[FACES[f][0]];
        vec3_t b = rotated[FACES[f][1]];
        vec3_t c = rotated[FACES[f][2]];
        vec3_t ab = {b.x - a.x, b.y - a.y, b.z - a.z};
        vec3_t ac = {c.x - a.x, c.y - a.y, c.z - a.z};
        float nz = ab.x * ac.y - ab.y * ac.x;
        /* After rotation, camera looks along -Z; keep faces with outward Z. */
        vec3_t n = {
            ab.y * ac.z - ab.z * ac.y,
            ab.z * ac.x - ab.x * ac.z,
            ab.x * ac.y - ab.y * ac.x,
        };
        (void)nz;
        if (n.z <= 0.0f) {
            continue;
        }

        point2_t p0 = projected[FACES[f][0]];
        point2_t p1 = projected[FACES[f][1]];
        point2_t p2 = projected[FACES[f][2]];
        point2_t p3 = projected[FACES[f][3]];

        lv_draw_triangle_dsc_t tri;
        lv_draw_triangle_dsc_init(&tri);
        tri.color = lv_color_hex(FACE_COLORS[f]);
        tri.opa = LV_OPA_80;

        tri.p[0].x = p0.x;
        tri.p[0].y = p0.y;
        tri.p[1].x = p1.x;
        tri.p[1].y = p1.y;
        tri.p[2].x = p2.x;
        tri.p[2].y = p2.y;
        lv_draw_triangle(&layer, &tri);

        tri.p[0].x = p0.x;
        tri.p[0].y = p0.y;
        tri.p[1].x = p2.x;
        tri.p[1].y = p2.y;
        tri.p[2].x = p3.x;
        tri.p[2].y = p3.y;
        lv_draw_triangle(&layer, &tri);
    }

    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(0xECF0F1);
    line.width = 2;
    line.opa = LV_OPA_COVER;
    line.round_start = 1;
    line.round_end = 1;

    for (int e = 0; e < 12; e++) {
        point2_t a = projected[EDGES[e][0]];
        point2_t b = projected[EDGES[e][1]];
        line.p1.x = a.x;
        line.p1.y = a.y;
        line.p2.x = b.x;
        line.p2.y = b.y;
        lv_draw_line(&layer, &line);
    }

    lv_canvas_finish_layer(cube->canvas, &layer);
}
