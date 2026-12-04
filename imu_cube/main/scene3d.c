#include "scene3d.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const char *TAG = "scene3d";

#define ROOM_HALF_X  10.0f
#define ROOM_HALF_Z  10.0f
#define ROOM_FLOOR_Y (-3.5f)
#define ROOM_CEIL_Y  3.5f
#define EYE_HEIGHT   0.0f

#define MOVE_DEADZONE_DEG 18.0f
#define MOVE_SPEED        4.5f
#define MAX_FACES         160

typedef struct {
    int16_t x, y;
} point2_t;

typedef enum {
    SHAPE_CUBE = 0,
    SHAPE_PYRAMID,
    SHAPE_OCTA,
    SHAPE_COUNT
} shape_id_t;

typedef struct {
    shape_id_t shape;
    vec3_t pos;
    float scale;
    float spin_rate;
    float bob_amp;
    float bob_phase;
    uint32_t color;
} object3d_t;

typedef struct {
    point2_t p[3];
    float depth;
    uint32_t color;
    uint8_t opa;
} tri_draw_t;

static object3d_t s_objects[10];

static float deg2rad(float d)
{
    return d * ((float)M_PI / 180.0f);
}

static float clampf(float v, float lo, float hi)
{
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

static vec3_t v3(float x, float y, float z)
{
    vec3_t r = {x, y, z};
    return r;
}

static vec3_t v3_add(vec3_t a, vec3_t b)
{
    return v3(a.x + b.x, a.y + b.y, a.z + b.z);
}

static vec3_t v3_scale(vec3_t a, float s)
{
    return v3(a.x * s, a.y * s, a.z * s);
}

static vec3_t v3_sub(vec3_t a, vec3_t b)
{
    return v3(a.x - b.x, a.y - b.y, a.z - b.z);
}

static float v3_dot(vec3_t a, vec3_t b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static vec3_t v3_cross(vec3_t a, vec3_t b)
{
    return v3(a.y * b.z - a.z * b.y,
              a.z * b.x - a.x * b.z,
              a.x * b.y - a.y * b.x);
}

static void init_objects(void)
{
    static const shape_id_t shapes[10] = {
        SHAPE_CUBE, SHAPE_PYRAMID, SHAPE_OCTA, SHAPE_CUBE, SHAPE_PYRAMID,
        SHAPE_OCTA, SHAPE_CUBE, SHAPE_PYRAMID, SHAPE_OCTA, SHAPE_CUBE,
    };
    static const uint32_t colors[10] = {
        0xE74C3C, 0x3498DB, 0x2ECC71, 0xF1C40F, 0x9B59B6,
        0xE67E22, 0x1ABC9C, 0xFF6B81, 0x54A0FF, 0xFDA7DF,
    };
    static const vec3_t positions[10] = {
        { -5.5f, -0.2f, -4.0f }, {  4.5f,  0.6f, -5.5f }, { -2.0f,  1.0f,  5.0f },
        {  6.0f, -0.5f,  3.0f }, { -6.5f,  0.8f,  2.5f }, {  1.5f,  1.2f, -6.5f },
        {  0.0f,  0.3f,  6.5f }, {  5.0f,  1.4f,  6.0f }, { -4.0f, -0.8f, -6.5f },
        {  3.0f,  0.0f,  0.5f },
    };

    for (int i = 0; i < 10; i++) {
        s_objects[i].shape = shapes[i];
        s_objects[i].pos = positions[i];
        s_objects[i].scale = 0.55f + (float)(i % 3) * 0.15f;
        s_objects[i].spin_rate = 0.35f + (float)(i % 5) * 0.12f;
        if (i & 1) {
            s_objects[i].spin_rate = -s_objects[i].spin_rate;
        }
        s_objects[i].bob_amp = 0.25f + (float)(i % 4) * 0.08f;
        s_objects[i].bob_phase = (float)i * 0.7f;
        s_objects[i].color = colors[i];
    }
}

void scene3d_reset_camera(scene3d_t *scene)
{
    if (!scene) {
        return;
    }
    scene->cam.x = 0.0f;
    scene->cam.y = EYE_HEIGHT;
    scene->cam.z = 0.0f;
    scene->cam.yaw_deg = 0.0f;
    scene->cam.pitch_deg = 0.0f;
    scene->cam.roll_deg = 0.0f;
}

esp_err_t scene3d_create(scene3d_t *scene, lv_obj_t *parent, uint16_t w, uint16_t h)
{
    memset(scene, 0, sizeof(*scene));
    scene->width = w;
    scene->height = h;
    scene->fov_scale = (float)((w < h ? w : h) * 0.85f);
    scene->time_s = 0.0f;
    scene3d_reset_camera(scene);
    init_objects();

    size_t buf_size = LV_CANVAS_BUF_SIZE(w, h, 16, LV_DRAW_BUF_STRIDE_ALIGN);
    scene->buf = heap_caps_malloc(buf_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!scene->buf) {
        scene->buf = heap_caps_malloc(buf_size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    if (!scene->buf) {
        ESP_LOGE(TAG, "canvas alloc failed (%u)", (unsigned)buf_size);
        return ESP_ERR_NO_MEM;
    }

    scene->canvas = lv_canvas_create(parent);
    if (!scene->canvas) {
        heap_caps_free(scene->buf);
        scene->buf = NULL;
        return ESP_FAIL;
    }

    lv_canvas_set_buffer(scene->canvas, scene->buf, w, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_center(scene->canvas);
    lv_obj_set_scrollable(scene->canvas, false);
    lv_canvas_fill_bg(scene->canvas, lv_color_hex(0x0B1220), LV_OPA_COVER);
    return ESP_OK;
}

void scene3d_destroy(scene3d_t *scene)
{
    if (!scene) {
        return;
    }
    if (scene->canvas) {
        lv_obj_delete(scene->canvas);
        scene->canvas = NULL;
    }
    if (scene->buf) {
        heap_caps_free(scene->buf);
        scene->buf = NULL;
    }
}

static float tilt_drive(float deg)
{
    if (deg > MOVE_DEADZONE_DEG) {
        return (deg - MOVE_DEADZONE_DEG) / 35.0f;
    }
    if (deg < -MOVE_DEADZONE_DEG) {
        return (deg + MOVE_DEADZONE_DEG) / 35.0f;
    }
    return 0.0f;
}

void scene3d_update_camera(scene3d_t *scene,
                           float roll_deg, float pitch_deg, float yaw_deg,
                           float dt_s)
{
    if (!scene) {
        return;
    }

    /* Device orientation = camera look. */
    scene->cam.yaw_deg = yaw_deg;
    scene->cam.pitch_deg = clampf(pitch_deg, -70.0f, 70.0f);
    scene->cam.roll_deg = clampf(roll_deg * 0.35f, -25.0f, 25.0f);

    float yaw = deg2rad(scene->cam.yaw_deg);
    float fwd_x = sinf(yaw);
    float fwd_z = -cosf(yaw);
    float right_x = cosf(yaw);
    float right_z = sinf(yaw);

    /* Tip beyond deadzone to walk / strafe on the floor plane. */
    float drive_fwd = clampf(-tilt_drive(pitch_deg), -1.0f, 1.0f);
    float drive_strafe = clampf(tilt_drive(roll_deg), -1.0f, 1.0f);

    scene->cam.x += (fwd_x * drive_fwd + right_x * drive_strafe) * MOVE_SPEED * dt_s;
    scene->cam.z += (fwd_z * drive_fwd + right_z * drive_strafe) * MOVE_SPEED * dt_s;
    scene->cam.y = EYE_HEIGHT;

    const float margin = 1.2f;
    scene->cam.x = clampf(scene->cam.x, -ROOM_HALF_X + margin, ROOM_HALF_X - margin);
    scene->cam.z = clampf(scene->cam.z, -ROOM_HALF_Z + margin, ROOM_HALF_Z - margin);

    scene->time_s += dt_s;
}

static vec3_t world_to_view(const camera3d_t *cam, vec3_t w)
{
    vec3_t p = v3_sub(w, v3(cam->x, cam->y, cam->z));

    float yaw = deg2rad(cam->yaw_deg);
    float pitch = deg2rad(cam->pitch_deg);
    float roll = deg2rad(cam->roll_deg);
    float cy = cosf(yaw), sy = sinf(yaw);
    float cp = cosf(pitch), sp = sinf(pitch);
    float cr = cosf(roll), sr = sinf(roll);

    /* Inverse camera yaw (Y), then pitch (X), then roll (Z). */
    float x1 = p.x * cy + p.z * sy;
    float y1 = p.y;
    float z1 = -p.x * sy + p.z * cy;

    float x2 = x1;
    float y2 = y1 * cp - z1 * sp;
    float z2 = y1 * sp + z1 * cp;

    vec3_t out;
    out.x = x2 * cr - y2 * sr;
    out.y = x2 * sr + y2 * cr;
    out.z = z2;
    return out;
}

static bool project_view(const scene3d_t *scene, vec3_t v, point2_t *out)
{
    if (v.z > -0.15f) {
        return false;
    }
    float inv_z = -1.0f / v.z;
    out->x = (int16_t)(scene->width * 0.5f + v.x * scene->fov_scale * inv_z);
    out->y = (int16_t)(scene->height * 0.5f - v.y * scene->fov_scale * inv_z);
    return true;
}

static int cmp_tri_depth(const void *a, const void *b)
{
    const tri_draw_t *ta = a;
    const tri_draw_t *tb = b;
    if (ta->depth < tb->depth) {
        return -1;
    }
    if (ta->depth > tb->depth) {
        return 1;
    }
    return 0;
}

static void push_triangle(tri_draw_t *tris, int *count,
                          const scene3d_t *scene,
                          vec3_t a, vec3_t b, vec3_t c,
                          uint32_t color, uint8_t opa)
{
    if (*count >= MAX_FACES) {
        return;
    }

    vec3_t va = world_to_view(&scene->cam, a);
    vec3_t vb = world_to_view(&scene->cam, b);
    vec3_t vc = world_to_view(&scene->cam, c);

    /* Back-face cull in view space (camera looks down -Z). */
    vec3_t ab = v3_sub(vb, va);
    vec3_t ac = v3_sub(vc, va);
    vec3_t n = v3_cross(ab, ac);
    if (v3_dot(n, va) >= 0.0f) {
        return;
    }

    point2_t pa, pb, pc;
    if (!project_view(scene, va, &pa) || !project_view(scene, vb, &pb) || !project_view(scene, vc, &pc)) {
        return;
    }

    tri_draw_t *t = &tris[(*count)++];
    t->p[0] = pa;
    t->p[1] = pb;
    t->p[2] = pc;
    t->depth = (va.z + vb.z + vc.z) * (1.0f / 3.0f);
    t->color = color;
    t->opa = opa;
}

static void push_quad(tri_draw_t *tris, int *count, const scene3d_t *scene,
                      vec3_t a, vec3_t b, vec3_t c, vec3_t d,
                      uint32_t color, uint8_t opa)
{
    push_triangle(tris, count, scene, a, b, c, color, opa);
    push_triangle(tris, count, scene, a, c, d, color, opa);
}

static void shade(uint32_t base, float factor, uint32_t *out)
{
    int r = (int)(((base >> 16) & 0xFF) * factor);
    int g = (int)(((base >> 8) & 0xFF) * factor);
    int b = (int)((base & 0xFF) * factor);
    if (r > 255) {
        r = 255;
    }
    if (g > 255) {
        g = 255;
    }
    if (b > 255) {
        b = 255;
    }
    *out = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void add_room(tri_draw_t *tris, int *count, const scene3d_t *scene)
{
    const float x0 = -ROOM_HALF_X, x1 = ROOM_HALF_X;
    const float z0 = -ROOM_HALF_Z, z1 = ROOM_HALF_Z;
    const float y0 = ROOM_FLOOR_Y, y1 = ROOM_CEIL_Y;

    /* Floor tiles */
    const int tiles = 4;
    for (int iz = 0; iz < tiles; iz++) {
        for (int ix = 0; ix < tiles; ix++) {
            float xa = x0 + (x1 - x0) * ((float)ix / tiles);
            float xb = x0 + (x1 - x0) * ((float)(ix + 1) / tiles);
            float za = z0 + (z1 - z0) * ((float)iz / tiles);
            float zb = z0 + (z1 - z0) * ((float)(iz + 1) / tiles);
            uint32_t col = ((ix + iz) & 1) ? 0x2C3E50 : 0x34495E;
            push_quad(tris, count, scene,
                      v3(xa, y0, za), v3(xb, y0, za), v3(xb, y0, zb), v3(xa, y0, zb),
                      col, LV_OPA_COVER);
        }
    }

    /* Ceiling */
    push_quad(tris, count, scene,
              v3(x0, y1, z0), v3(x0, y1, z1), v3(x1, y1, z1), v3(x1, y1, z0),
              0x1B2838, LV_OPA_COVER);

    /* Walls */
    push_quad(tris, count, scene,
              v3(x0, y0, z0), v3(x1, y0, z0), v3(x1, y1, z0), v3(x0, y1, z0),
              0x3D566E, LV_OPA_COVER);
    push_quad(tris, count, scene,
              v3(x1, y0, z1), v3(x0, y0, z1), v3(x0, y1, z1), v3(x1, y1, z1),
              0x4A6741, LV_OPA_COVER);
    push_quad(tris, count, scene,
              v3(x0, y0, z1), v3(x0, y0, z0), v3(x0, y1, z0), v3(x0, y1, z1),
              0x6C5B7B, LV_OPA_COVER);
    push_quad(tris, count, scene,
              v3(x1, y0, z0), v3(x1, y0, z1), v3(x1, y1, z1), v3(x1, y1, z0),
              0xC0392B, LV_OPA_COVER);
}

static void local_to_world(vec3_t local, vec3_t origin, float scale, float yaw,
                           vec3_t *out)
{
    float c = cosf(yaw), s = sinf(yaw);
    float x = local.x * scale;
    float y = local.y * scale;
    float z = local.z * scale;
    out->x = origin.x + x * c - z * s;
    out->y = origin.y + y;
    out->z = origin.z + x * s + z * c;
}

static void add_cube_object(tri_draw_t *tris, int *count, const scene3d_t *scene,
                            const object3d_t *obj, vec3_t origin, float yaw)
{
    static const vec3_t v[8] = {
        {-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1},
        {-1, -1,  1}, {1, -1,  1}, {1, 1,  1}, {-1, 1,  1},
    };
    static const uint8_t faces[6][4] = {
        {0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7},
        {1, 5, 6, 2}, {4, 5, 1, 0}, {3, 2, 6, 7},
    };
    static const float shade_f[6] = {0.95f, 0.75f, 0.85f, 0.70f, 0.60f, 1.0f};

    vec3_t w[8];
    for (int i = 0; i < 8; i++) {
        local_to_world(v[i], origin, obj->scale, yaw, &w[i]);
    }
    for (int f = 0; f < 6; f++) {
        uint32_t col;
        shade(obj->color, shade_f[f], &col);
        push_quad(tris, count, scene, w[faces[f][0]], w[faces[f][1]],
                  w[faces[f][2]], w[faces[f][3]], col, LV_OPA_90);
    }
}

static void add_pyramid_object(tri_draw_t *tris, int *count, const scene3d_t *scene,
                               const object3d_t *obj, vec3_t origin, float yaw)
{
    vec3_t tip, b0, b1, b2, b3;
    local_to_world(v3(0, 1.2f, 0), origin, obj->scale, yaw, &tip);
    local_to_world(v3(-1, -1, -1), origin, obj->scale, yaw, &b0);
    local_to_world(v3(1, -1, -1), origin, obj->scale, yaw, &b1);
    local_to_world(v3(1, -1, 1), origin, obj->scale, yaw, &b2);
    local_to_world(v3(-1, -1, 1), origin, obj->scale, yaw, &b3);

    uint32_t c0, c1, c2, c3, c4;
    shade(obj->color, 1.0f, &c0);
    shade(obj->color, 0.85f, &c1);
    shade(obj->color, 0.7f, &c2);
    shade(obj->color, 0.55f, &c3);
    shade(obj->color, 0.45f, &c4);

    push_triangle(tris, count, scene, tip, b0, b1, c0, LV_OPA_90);
    push_triangle(tris, count, scene, tip, b1, b2, c1, LV_OPA_90);
    push_triangle(tris, count, scene, tip, b2, b3, c2, LV_OPA_90);
    push_triangle(tris, count, scene, tip, b3, b0, c3, LV_OPA_90);
    push_quad(tris, count, scene, b0, b3, b2, b1, c4, LV_OPA_90);
}

static void add_octa_object(tri_draw_t *tris, int *count, const scene3d_t *scene,
                            const object3d_t *obj, vec3_t origin, float yaw)
{
    vec3_t top, bot, e0, e1, e2, e3;
    local_to_world(v3(0, 1.2f, 0), origin, obj->scale, yaw, &top);
    local_to_world(v3(0, -1.2f, 0), origin, obj->scale, yaw, &bot);
    local_to_world(v3(1, 0, 0), origin, obj->scale, yaw, &e0);
    local_to_world(v3(0, 0, 1), origin, obj->scale, yaw, &e1);
    local_to_world(v3(-1, 0, 0), origin, obj->scale, yaw, &e2);
    local_to_world(v3(0, 0, -1), origin, obj->scale, yaw, &e3);

    uint32_t cols[4];
    shade(obj->color, 1.00f, &cols[0]);
    shade(obj->color, 0.80f, &cols[1]);
    shade(obj->color, 0.65f, &cols[2]);
    shade(obj->color, 0.50f, &cols[3]);

    push_triangle(tris, count, scene, top, e0, e1, cols[0], LV_OPA_90);
    push_triangle(tris, count, scene, top, e1, e2, cols[1], LV_OPA_90);
    push_triangle(tris, count, scene, top, e2, e3, cols[2], LV_OPA_90);
    push_triangle(tris, count, scene, top, e3, e0, cols[3], LV_OPA_90);
    push_triangle(tris, count, scene, bot, e1, e0, cols[3], LV_OPA_90);
    push_triangle(tris, count, scene, bot, e2, e1, cols[2], LV_OPA_90);
    push_triangle(tris, count, scene, bot, e3, e2, cols[1], LV_OPA_90);
    push_triangle(tris, count, scene, bot, e0, e3, cols[0], LV_OPA_90);
}

void scene3d_draw(scene3d_t *scene)
{
    if (!scene || !scene->canvas) {
        return;
    }

    static tri_draw_t tris[MAX_FACES];
    int n = 0;

    add_room(tris, &n, scene);

    for (int i = 0; i < 10; i++) {
        object3d_t *obj = &s_objects[i];
        vec3_t origin = obj->pos;
        origin.y += sinf(scene->time_s * 1.3f + obj->bob_phase) * obj->bob_amp;
        float yaw = scene->time_s * obj->spin_rate;

        switch (obj->shape) {
        case SHAPE_CUBE:
            add_cube_object(tris, &n, scene, obj, origin, yaw);
            break;
        case SHAPE_PYRAMID:
            add_pyramid_object(tris, &n, scene, obj, origin, yaw);
            break;
        case SHAPE_OCTA:
        default:
            add_octa_object(tris, &n, scene, obj, origin, yaw);
            break;
        }
    }

    qsort(tris, n, sizeof(tris[0]), cmp_tri_depth);

    lv_canvas_fill_bg(scene->canvas, lv_color_hex(0x0B1220), LV_OPA_COVER);

    lv_layer_t layer;
    lv_canvas_init_layer(scene->canvas, &layer);

    lv_draw_triangle_dsc_t tri;
    lv_draw_triangle_dsc_init(&tri);

    for (int i = 0; i < n; i++) {
        tri.color = lv_color_hex(tris[i].color);
        tri.opa = tris[i].opa;
        tri.p[0].x = tris[i].p[0].x;
        tri.p[0].y = tris[i].p[0].y;
        tri.p[1].x = tris[i].p[1].x;
        tri.p[1].y = tris[i].p[1].y;
        tri.p[2].x = tris[i].p[2].x;
        tri.p[2].y = tris[i].p[2].y;
        lv_draw_triangle(&layer, &tri);
    }

    lv_canvas_finish_layer(scene->canvas, &layer);
}
