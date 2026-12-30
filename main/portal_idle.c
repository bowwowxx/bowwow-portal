/* 待機小動畫：塔頂燈一直呼吸，小流星 5～10 秒一次，流星雨約 10 分鐘一場。
 * 全息球和霓虹招牌各自 10～30 秒演一次，其他的 10～30 秒輪一樣。
 * 每一格只重畫有變的小塊。圖由 tools/make_idle_assets.py 產生。 */
#include "portal_idle.h"
#include "lvgl.h"
#include <math.h>
#include <string.h>

#define ASSET(n) extern const uint8_t n##_bin[] asm("_binary_" #n "_bin_start")
ASSET(front); ASSET(win_dgx); ASSET(win_hermes); ASSET(lamp); ASSET(neon); ASSET(flash); ASSET(flame); ASSET(car);

#define FRAME_MS 33
#define SHOWER_EVERY (10 * 60 * 1000)
enum { CAR, WINDOWS, TUBE, ROTATING, SHOWER = ROTATING, NONE };
static const int length[] = {7000, 7000, 8000, 10000};

typedef struct { float x, y, z; uint32_t start, life; } meteor_t;   /* z：0 遠、1 近 */
static meteor_t meteors[18];
static struct { float x, start, r, phase; } dots[12];
static int picks[5];                  /* 0～17 DGX，18～35 Hermes */

static lv_image_dsc_t front_img, win_img[2], lamp_img, neon_img, flash_img, flame_img, car_img;
static lv_obj_t *sky, *near;          /* 大樓後面、大樓上面 */
static bool running, tube_ok;
static int act = NONE, last_act = NONE;
static uint32_t now, act_start, next_act, next_small, next_shower;
static int lamp_opa, act_key;
static struct { uint32_t start, length; } ball = {.length = 6000}, neon = {.length = 2600};   /* 不排隊，start 是下一次開演的時間 */

static void image_dsc(lv_image_dsc_t *d, const uint8_t *data, int w, int h)
{
    *d = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC, .w = w, .h = h, .stride = w * 2,
        .cf = LV_COLOR_FORMAT_RGB565A8}, .data = data, .data_size = w * h * 3};
}
static float rnd(float lo, float hi) { return lo + (hi - lo) * lv_rand(0, 10000) / 10000.0f; }
static float clampf(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float bell(float p, float edge) { return clampf(LV_MIN(p, 1 - p) / edge); }
static bool past(uint32_t t) { return (int32_t)(now - t) >= 0; }
static float progress(void) { return (float)(now - act_start) / length[act]; }
/* 還沒開演時是負的，演完大於等於 1 */
static float solo_progress(uint32_t start, uint32_t len) { return (float)(int32_t)(now - start) / len; }

/* ---- 重畫範圍：這一格畫到的地方，下一格也要重畫才擦得掉 ---- */
static struct { lv_obj_t *o; lv_area_t a; } drawn[24];
static int ndrawn;
static void touch(lv_obj_t *o, int x1, int y1, int x2, int y2)
{
    lv_area_t a = {x1, y1, x2, y2};
    lv_obj_invalidate_area(o, &a);
    if (ndrawn < 24) { drawn[ndrawn].o = o; drawn[ndrawn++].a = a; }
}

/* ---- 畫圖 ---- */
static void image(lv_layer_t *layer, const lv_image_dsc_t *img, int x, int y, int opa, int rotation)
{
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = img;
    d.opa = opa;
    d.rotation = rotation;
    d.pivot.x = img->header.w / 2;
    d.pivot.y = img->header.h / 2;
    lv_area_t a = {x, y, x + img->header.w - 1, y + img->header.h - 1};
    lv_draw_image(layer, &d, &a);
}
/* 只露出圖的一部分 */
static void image_part(lv_layer_t *layer, const lv_image_dsc_t *img, int x, int y, int opa, lv_area_t part)
{
    lv_area_t clip = layer->_clip_area;
    lv_area_t *c = &layer->_clip_area;
    c->x1 = LV_MAX(clip.x1, part.x1); c->y1 = LV_MAX(clip.y1, part.y1);
    c->x2 = LV_MIN(clip.x2, part.x2); c->y2 = LV_MIN(clip.y2, part.y2);
    if (c->x1 <= c->x2 && c->y1 <= c->y2) image(layer, img, x, y, opa, 0);
    layer->_clip_area = clip;
}
static void line(lv_layer_t *layer, float x1, float y1, float x2, float y2, float w, uint32_t col, float opa)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.p1.x = x1; d.p1.y = y1; d.p2.x = x2; d.p2.y = y2;
    d.width = LV_MAX(1, (int)(w + .5f));
    d.color = lv_color_hex(col);
    d.opa = 255 * clampf(opa);
    lv_draw_line(layer, &d);
}
static void dot(lv_layer_t *layer, float x, float y, float r, uint32_t col, float opa)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(col);
    d.bg_opa = 255 * clampf(opa);
    d.radius = LV_RADIUS_CIRCLE;
    lv_area_t a = {lroundf(x - r), lroundf(y - r), lroundf(x + r), lroundf(y + r)};
    lv_draw_rect(layer, &d, &a);
}

/* ---- 流星 ---- */
static bool meteor_at(const meteor_t *m, float *k, float *x, float *y, float *len)
{
    if (!m->life || !past(m->start) || now - m->start >= m->life) return false;
    *k = (float)(now - m->start) / m->life;
    float dist = *k * (90 + 90 * m->z);
    *x = m->x - dist;
    *y = m->y + dist * .44f;
    *len = (30 + 50 * m->z) * LV_MIN(1, *k * 3);
    return true;
}
static void draw_meteor(lv_layer_t *layer, const meteor_t *m)
{
    float k, x, y, len;
    if (!meteor_at(m, &k, &x, &y, &len)) return;
    float opa = bell(k, .25f) * (.35f + .65f * m->z), dx = len * .915f / 6, dy = -len * .403f / 6;
    for (int i = 5; i >= 0; i--)
        line(layer, x + dx * i, y + dy * i, x + dx * (i + 1), y + dy * (i + 1), .8f + 1.3f * m->z, i ? 0xa8d8ff : 0xf0faff,
             opa * (1 - i / 6.0f));
    if (m->z > .7f) {
        dot(layer, x, y, 3, 0x9fdcff, opa * .4f);
        dot(layer, x, y, 1, 0xffffff, opa);
    }
}

/* ---- 時光車：飛進來、加速、一閃消失，留下兩道火痕 ---- */
#define JUMP .62f
#define FLAME_X 560
static void car_at(float p, float *x, float *y)
{
    float t = (p - .45f) / (JUMP - .45f), u = p < .45f ? p / .45f * .62f : .62f + .38f * t * t;
    *x = -40 + u * 760;
    float rise = LV_MAX(0, 1 - LV_MAX(0, *x) / 200);
    *y = 52 + 46 * rise * rise + (p < .45f ? 1.5f * sinf(p * 40) : 0);
}
static void draw_car(lv_layer_t *layer, float p)
{
    float x, y;
    car_at(LV_MIN(p, JUMP), &x, &y);
    if (x > FLAME_X + 4) {
        int top = 47, n = (now / 80) % 4;
        float fade = p < JUMP ? 1 : 1 - (p - JUMP) / (1 - JUMP);
        image_part(layer, &flame_img, FLAME_X, top - n * 18, 255 * clampf(fade),
                   (lv_area_t){FLAME_X, top, LV_MIN(x, FLAME_X + 159), top + 17});
    }
    if (p < JUMP) image(layer, &car_img, lroundf(x) - 38, lroundf(y) - 13, 255, x < 200 ? -70 * LV_MAX(0, 1 - x / 200) : 0);
    float f = 1 - fabsf(p - JUMP) / .035f;
    if (f > 0) image(layer, &flash_img, 720 + 12 - 46, 52 - 46, 255 * clampf(f), 0);
}

static void ball_at(float p, float *y, float *w, float *opa)
{
    float k = fmodf(p * 2, 1);
    *y = 243 + k * 62;
    float d = (*y - 268) / 42;
    *w = 47 * sqrtf(LV_MAX(0, 1 - d * d));
    *opa = sinf(k * 3.14159f);
}
static int window_mask(float p)
{
    int m = 0;
    for (int i = 0; i < 5; i++) if (p > i * .1f && p < i * .1f + .55f) m |= 1 << i;
    return m;
}
static bool neon_off(float p)
{
    return (p > .05f && p < .1f) || (p > .16f && p < .19f) || (p > .45f && p < .62f) || (p > .68f && p < .71f);
}

static void draw_sky(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    const lv_area_t clip = layer->_clip_area;
    if (!running || clip.y2 < 33) return;
    layer->_clip_area.y1 = LV_MAX(clip.y1, 33);     /* 不畫進標題列 */
    if (lamp_opa) image(layer, &lamp_img, 579, 57, lamp_opa, 0);
    for (int i = 0; i < 18; i++) draw_meteor(layer, &meteors[i]);
    if (act == CAR) draw_car(layer, progress());
    layer->_clip_area = clip;
}
static void draw_near(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    if (!running) return;
    float b = solo_progress(ball.start, ball.length);
    if (b >= 0 && b < 1) {
        float y, w, opa;
        ball_at(b, &y, &w, &opa);
        for (int i = 0; i < 28; i++) {
            float a = i * 6.28318f / 28, c = (i + 1) * 6.28318f / 28;
            line(layer, 387 + w * cosf(a), y + w * .2f * sinf(a), 387 + w * cosf(c), y + w * .2f * sinf(c), 2, 0xb4fcff, opa);
        }
    }
    if (neon_off(solo_progress(neon.start, neon.length))) image(layer, &neon_img, 176, 238, 255, 0);
    if (act >= ROTATING) return;
    float p = progress();
    if (act == WINDOWS) {
        for (int i = 0, m = window_mask(p); i < 5; i++) {
            if (!(m >> i & 1)) continue;
            int hermes = picks[i] / 18, row = picks[i] % 18 / 3, col = picks[i] % 3;
            /* 每格窗戶的外框，彼此不重疊 */
            static const short dx[2][4] = {{304, 320, 333, 348}, {560, 570, 581, 594}}, dy[2][3] = {{90, 94, 99}, {173, 177, 182}};
            int y = dy[hermes][col] + lroundf(row * (hermes ? 14.4f : 15.9f));
            image_part(layer, &win_img[hermes], hermes ? 560 : 304, hermes ? 171 : 88, 255,
                       (lv_area_t){dx[hermes][col], y, dx[hermes][col + 1] - 1, y + 13});
        }
    } else if (act == TUBE) {
        for (int i = 0; i < 12; i++) {
            float k = (p - dots[i].start) / .45f;
            if (k <= 0 || k >= 1) continue;
            float x = dots[i].x + 2 * sinf(k * 6 + dots[i].phase), y = 218 - k * 82, opa = bell(k, .25f);
            dot(layer, x, y, dots[i].r * 2, 0x39ff9c, opa * .35f);
            dot(layer, x, y, dots[i].r * .7f, 0xc9ffe4, opa);
        }
    }
}

/* ---- 節目表 ---- */
static void add_meteor(int i, float x, float y, uint32_t start, uint32_t life, float z)
{
    meteors[i] = (meteor_t){x, y, z, start, life};
}
static void play(int which)
{
    act = last_act = which;
    act_start = now;
    act_key = -1;
    if (which == SHOWER) {
        for (int i = 0; i < 18; i++) {
            float z = rnd(.35f, 1);
            add_meteor(i, 120 + fmodf(i * .618f + rnd(0, .12f), 1) * 760, rnd(34, 56), now + i * 465 + (int)rnd(0, 300),
                       1700 - 500 * z, z);
        }
    } else if (which == WINDOWS) {
        for (int i = 0; i < 5; i++) {
            bool again;
            do {
                picks[i] = lv_rand(0, 35);
                again = false;
                for (int j = 0; j < i; j++) again |= picks[j] == picks[i];
            } while (again);
        }
    } else if (which == TUBE) {
        for (int i = 0; i < 12; i++) {
            dots[i].x = rnd(460, 494);
            dots[i].start = i / 12.0f * .55f;
            dots[i].r = rnd(1, 2.3f);
            dots[i].phase = rnd(0, 6);
        }
    }
}
static uint32_t soon(void) { return now + lv_rand(10000, 30000); }

static void invalidate_windows(void)
{
    static const lv_area_t windows[] = {{304, 88, 347, 193}, {560, 171, 593, 266}};
    lv_obj_invalidate_area(near, &windows[0]);
    lv_obj_invalidate_area(near, &windows[1]);
}
/* 全息球和霓虹招牌：各走各的時間 */
static void tick_solo(void)
{
    static const lv_area_t sign = {176, 238, 211, 277};
    static bool was_off;
    float p = solo_progress(ball.start, ball.length), y, w, o;
    if (p >= 1) {
        ball.start = soon();
    } else if (p >= 0) {
        ball_at(p, &y, &w, &o);
        touch(near, 387 - w - 3, y - w * .2f - 3, 387 + w + 3, y + w * .2f + 3);
    }
    p = solo_progress(neon.start, neon.length);
    if (neon_off(p) != was_off) {
        was_off = !was_off;
        lv_obj_invalidate_area(near, &sign);
    }
    if (p >= 1) neon.start = soon();
}
static void tick(lv_timer_t *t)
{
    (void)t;
    if (!running) return;
    now = lv_tick_get();
    for (int i = 0; i < ndrawn; i++) lv_obj_invalidate_area(drawn[i].o, &drawn[i].a);
    ndrawn = 0;

    if (act != NONE && now - act_start >= (uint32_t)length[act]) {
        if (act == WINDOWS) invalidate_windows();
        act = NONE;
        next_act = soon();
    }
    if (act == NONE && past(next_shower)) {
        next_shower = now + SHOWER_EVERY;
        play(SHOWER);
    } else if (act == NONE && past(next_act)) {
        int which;
        do which = lv_rand(0, ROTATING - 1); while (which == last_act || (which == TUBE && !tube_ok));
        play(which);
    }
    if (act != SHOWER && past(next_small)) {
        static const short from[3][2] = {{170, 300}, {520, 580}, {700, 820}};
        int area = lv_rand(0, 2), n = lv_rand(1, 3);
        float x = rnd(from[area][0], from[area][1]);
        for (int i = 0; i < n; i++)
            add_meteor(i, x + i * rnd(20, 50), rnd(34, 52), now + i * lv_rand(200, 550), 1100, rnd(.3f, .7f));
        next_small = now + lv_rand(5000, 10000);
    }

    int opa = 107 * (1 - cosf(now % 4000 / 4000.0f * 6.28318f));
    if (LV_ABS(opa - lamp_opa) > 5) {
        lamp_opa = opa;
        lv_area_t a = {579, 57, 619, 97};
        lv_obj_invalidate_area(sky, &a);
    }
    for (int i = 0; i < 18; i++) {
        float k, x, y, len;
        if (meteor_at(&meteors[i], &k, &x, &y, &len)) touch(sky, x - 6, y - len * .403f - 4, x + len * .915f + 4, y + 6);
    }
    tick_solo();
    if (act == NONE || act == SHOWER) return;
    float p = progress(), x, y;
    if (act == CAR) {
        car_at(LV_MIN(p, JUMP), &x, &y);
        if (p < JUMP) touch(sky, x - 44, y - 22, x + 44, y + 26);
        if (x > FLAME_X) touch(sky, FLAME_X, 47, FLAME_X + 159, 64);
        if (fabsf(p - JUMP) < .035f) touch(sky, 686, 33, 777, 97);
    } else if (act == TUBE) {
        touch(near, 450, 128, 506, 226);
    } else {
        int key = window_mask(p);
        if (key == act_key) return;
        act_key = key;
        invalidate_windows();
    }
}

static lv_obj_t *canvas(lv_event_cb_t draw)
{
    lv_obj_t *o = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, 800, 320);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(o, draw, LV_EVENT_DRAW_MAIN, NULL);
    return o;
}
void portal_idle_create(void)
{
    image_dsc(&front_img, front_bin, 480, 116);
    image_dsc(&win_img[0], win_dgx_bin, 44, 106);
    image_dsc(&win_img[1], win_hermes_bin, 34, 96);
    image_dsc(&lamp_img, lamp_bin, 41, 41);
    image_dsc(&neon_img, neon_bin, 36, 40);
    image_dsc(&flash_img, flash_bin, 92, 92);
    image_dsc(&flame_img, flame_bin, 160, 72);
    image_dsc(&car_img, car_bin, 76, 30);
    sky = canvas(draw_sky);
    lv_obj_t *front = lv_image_create(lv_screen_active());
    lv_image_set_src(front, &front_img);
    lv_obj_set_pos(front, 168, 34);
    near = canvas(draw_near);
    lv_timer_create(tick, FRAME_MS, NULL);
    next_shower = lv_tick_get() + SHOWER_EVERY;
}
void portal_idle_run(bool on, bool backup_ok)
{
    tube_ok = backup_ok;
    if (on == running) return;
    running = on;
    now = lv_tick_get();
    act = NONE;
    lamp_opa = ndrawn = 0;
    memset(meteors, 0, sizeof meteors);
    next_act = soon();
    ball.start = soon();
    neon.start = soon();
    next_small = now + 2000;
    lv_obj_invalidate(sky);
    lv_obj_invalidate(near);
}
