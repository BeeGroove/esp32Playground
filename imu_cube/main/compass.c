#include "compass.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Technical instrument palette */
#define COL_BG        0x0A0E14
#define COL_BEZEL     0x1A2332
#define COL_RING      0x3D5A73
#define COL_TICK_MIN  0x4A6785
#define COL_TICK_MAJ  0xA8C5D8
#define COL_CARDINAL  0xFF5A4E
#define COL_NUM       0x7FDBCA
#define COL_CROSS     0x2E4057
#define COL_LUBBER    0xF0C040
#define COL_NEEDLE_N  0xFF5A4E
#define COL_NEEDLE_S  0x8FA4B8
#define COL_HUD       0x5CE1E6
#define COL_DIM       0x5A6A7A

static const char *TAG = "compass";

static float deg2rad(float d)
{
    return d * ((float)M_PI / 180.0f);
}

static int norm360(int deg)
{
    deg %= 360;
    if (deg < 0) {
        deg += 360;
    }
    return deg;
}

static void polar(int16_t cx, int16_t cy, float deg, float r, int16_t *x, int16_t *y)
{
    float a = deg2rad(deg);
    *x = (int16_t)(cx + sinf(a) * r);
    *y = (int16_t)(cy - cosf(a) * r);
}

esp_err_t compass_create(compass_t *c, lv_obj_t *parent, uint16_t w, uint16_t h)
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
        ESP_LOGE(TAG, "canvas alloc failed (%u)", (unsigned)buf_size);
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
    lv_canvas_fill_bg(c->canvas, lv_color_hex(COL_BG), LV_OPA_COVER);
    return ESP_OK;
}

void compass_destroy(compass_t *c)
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

static void draw_line(lv_layer_t *layer, int16_t x1, int16_t y1, int16_t x2, int16_t y2,
                      uint32_t color, int32_t width)
{
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(color);
    line.width = width;
    line.opa = LV_OPA_COVER;
    line.round_start = 0;
    line.round_end = 0;
    line.p1.x = x1;
    line.p1.y = y1;
    line.p2.x = x2;
    line.p2.y = y2;
    lv_draw_line(layer, &line);
}

static void draw_text(lv_layer_t *layer, const char *txt, int16_t x, int16_t y,
                      int16_t w, int16_t h, uint32_t color)
{
    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.color = lv_color_hex(color);
    dsc.font = &lv_font_montserrat_14;
    dsc.text = txt;
    dsc.opa = LV_OPA_COVER;
    lv_area_t area = {x, y, x + w, y + h};
    lv_draw_label(layer, &dsc, &area);
}

static void draw_ring(lv_layer_t *layer, int16_t cx, int16_t cy, uint16_t radius,
                      uint32_t color, int32_t width)
{
    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    arc.color = lv_color_hex(color);
    arc.width = width;
    arc.opa = LV_OPA_COVER;
    arc.center.x = cx;
    arc.center.y = cy;
    arc.radius = radius;
    arc.start_angle = 0;
    arc.end_angle = 360;
    lv_draw_arc(layer, &arc);
}

static void draw_box(lv_layer_t *layer, int16_t x1, int16_t y1, int16_t x2, int16_t y2,
                     uint32_t border, uint32_t fill)
{
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = lv_color_hex(fill);
    rect.bg_opa = LV_OPA_COVER;
    rect.border_color = lv_color_hex(border);
    rect.border_width = 1;
    rect.radius = 0;
    lv_area_t area = {x1, y1, x2, y2};
    lv_draw_rect(layer, &rect, &area);
}

void compass_draw(compass_t *c, float yaw_deg)
{
    if (!c || !c->canvas) {
        return;
    }

    const int16_t cx = (int16_t)(c->width / 2);
    /* Leave room for top title + bottom HDG box */
    const int16_t cy = (int16_t)(c->height / 2 + 2);
    int16_t radius = (int16_t)((c->width < c->height ? c->width : c->height) / 2 - 18);
    if (radius < 40) {
        radius = 40;
    }

    int heading = norm360((int)(yaw_deg + (yaw_deg >= 0.0f ? 0.5f : -0.5f)));
    float card_rot = yaw_deg; /* card rotates under fixed lubber */

    lv_canvas_fill_bg(c->canvas, lv_color_hex(COL_BG), LV_OPA_COVER);

    lv_layer_t layer;
    lv_canvas_init_layer(c->canvas, &layer);

    /* Panel chrome */
    draw_box(&layer, 1, 1, (int16_t)c->width - 2, (int16_t)c->height - 2, COL_BEZEL, COL_BG);

    /* Bezel rings */
    draw_ring(&layer, cx, cy, (uint16_t)(radius + 6), COL_BEZEL, 5);
    draw_ring(&layer, cx, cy, (uint16_t)radius, COL_RING, 2);
    draw_ring(&layer, cx, cy, (uint16_t)(radius - 16), COL_CROSS, 1);
    draw_ring(&layer, cx, cy, (uint16_t)(radius / 3), COL_CROSS, 1);

    /* Fixed crosshair / reticule */
    draw_line(&layer, (int16_t)(cx - radius + 18), cy, (int16_t)(cx + radius - 18), cy, COL_CROSS, 1);
    draw_line(&layer, cx, (int16_t)(cy - radius + 18), cx, (int16_t)(cy + radius - 18), COL_CROSS, 1);
    /* 45° dashed feel via short segments */
    for (int i = 0; i < 4; i++) {
        float a = 45.0f + i * 90.0f;
        int16_t x0, y0, x1, y1;
        polar(cx, cy, a, (float)radius * 0.38f, &x0, &y0);
        polar(cx, cy, a, (float)radius * 0.55f, &x1, &y1);
        draw_line(&layer, x0, y0, x1, y1, COL_CROSS, 1);
    }

    /*
     * Rotating compass card: a bearing mark is drawn at screen angle (mark - yaw)
     * so the current heading sits under the top lubber line.
     */
    for (int mark = 0; mark < 360; mark += 5) {
        float screen_deg = (float)mark - card_rot;
        int maj10 = (mark % 10) == 0;
        int maj30 = (mark % 30) == 0;
        int maj90 = (mark % 90) == 0;

        float tick_len = maj90 ? 14.0f : (maj30 ? 11.0f : (maj10 ? 7.0f : 4.0f));
        uint32_t tick_col = maj90 ? COL_CARDINAL : (maj10 ? COL_TICK_MAJ : COL_TICK_MIN);
        int tick_w = maj90 ? 2 : 1;

        int16_t x0, y0, x1, y1;
        polar(cx, cy, screen_deg, (float)radius - 2.0f, &x1, &y1);
        polar(cx, cy, screen_deg, (float)radius - 2.0f - tick_len, &x0, &y0);
        draw_line(&layer, x0, y0, x1, y1, tick_col, tick_w);
        (void)maj30;
    }

    /* Fixed lubber line / aircraft index at top (0° screen = North of dial) */
    {
        int16_t lx0 = cx;
        int16_t ly0 = (int16_t)(cy - radius - 2);
        int16_t ly1 = (int16_t)(cy - radius + 16);
        draw_line(&layer, lx0, ly0, lx0, ly1, COL_LUBBER, 2);
        /* Chevron */
        draw_line(&layer, lx0, ly1, (int16_t)(lx0 - 6), (int16_t)(ly1 - 8), COL_LUBBER, 2);
        draw_line(&layer, lx0, ly1, (int16_t)(lx0 + 6), (int16_t)(ly1 - 8), COL_LUBBER, 2);
    }

    /* Dual needle: heading pointer + reciprocal */
    {
        int16_t tip_x, tip_y, tail_x, tail_y, wing_l_x, wing_l_y, wing_r_x, wing_r_y;
        polar(cx, cy, 0.0f, (float)radius - 20.0f, &tip_x, &tip_y); /* always under lubber visually via card */
        /* Actual heading needle fixed to lubber for HSI-like look; draw aircraft glyph at center */
        (void)tip_x;
        (void)tip_y;

        /* Aircraft symbol (fixed), nose toward lubber */
        polar(cx, cy, 0.0f, 18.0f, &tip_x, &tip_y);
        polar(cx, cy, 180.0f, 14.0f, &tail_x, &tail_y);
        polar(cx, cy, 90.0f, 12.0f, &wing_r_x, &wing_r_y);
        polar(cx, cy, 270.0f, 12.0f, &wing_l_x, &wing_l_y);
        draw_line(&layer, tip_x, tip_y, tail_x, tail_y, COL_LUBBER, 2);
        draw_line(&layer, wing_l_x, wing_l_y, wing_r_x, wing_r_y, COL_LUBBER, 2);
        draw_line(&layer, cx, cy, tip_x, tip_y, COL_NEEDLE_N, 2);

        /* Small heading bug on outer ring at lubber */
        polar(cx, cy, 0.0f, (float)radius + 2.0f, &tip_x, &tip_y);
        draw_line(&layer, (int16_t)(cx - 5), (int16_t)(cy - radius - 1),
                  (int16_t)(cx + 5), (int16_t)(cy - radius - 1), COL_NEEDLE_N, 2);
        (void)COL_NEEDLE_S;
    }

    /* Center hub */
    {
        lv_draw_rect_dsc_t hub;
        lv_draw_rect_dsc_init(&hub);
        hub.bg_color = lv_color_hex(COL_LUBBER);
        hub.bg_opa = LV_OPA_COVER;
        hub.radius = LV_RADIUS_CIRCLE;
        hub.border_width = 0;
        lv_area_t hub_area = {cx - 3, cy - 3, cx + 3, cy + 3};
        lv_draw_rect(&layer, &hub, &hub_area);
    }

    /* Technical readouts */
    char hdg_box[24];
    char brg_box[24];
    snprintf(hdg_box, sizeof(hdg_box), "HDG %03d.%01d", heading, 0);
    int recip = norm360(heading + 180);
    snprintf(brg_box, sizeof(brg_box), "RCIP %03d", recip);

    int16_t box_y = (int16_t)(c->height - 36);
    draw_box(&layer, 4, box_y, (int16_t)(c->width / 2 - 3), (int16_t)(c->height - 4), COL_HUD, COL_BEZEL);
    draw_box(&layer, (int16_t)(c->width / 2 + 2), box_y, (int16_t)(c->width - 5), (int16_t)(c->height - 4),
             COL_DIM, COL_BEZEL);
    draw_text(&layer, hdg_box, 8, (int16_t)(box_y + 8), 80, 18, COL_HUD);
    draw_text(&layer, brg_box, (int16_t)(c->width / 2 + 6), (int16_t)(box_y + 8), 80, 18, COL_DIM);

    /* Side scale marks (fixed reference) */
    for (int d = -20; d <= 20; d += 10) {
        if (d == 0) {
            continue;
        }
        int16_t y = (int16_t)(cy + d);
        draw_line(&layer, 3, y, 8, y, COL_TICK_MIN, 1);
        draw_line(&layer, (int16_t)(c->width - 9), y, (int16_t)(c->width - 4), y, COL_TICK_MIN, 1);
    }

    lv_canvas_finish_layer(c->canvas, &layer);
}
