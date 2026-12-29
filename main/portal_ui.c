/* Bowwow Portal 畫面：平常安靜，有事的居民才出現。只顯示，不控制任何系統。 */
#include "portal_ui.h"
#include "portal_idle.h"
#include "lvgl.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

LV_FONT_DECLARE(portal_font_16)
LV_FONT_DECLARE(portal_font_20)
#define F16 &portal_font_16
#define F20 &portal_font_20

#define ASSET(n) extern const uint8_t n##_bin[] asm("_binary_" #n "_bin_start")
ASSET(city); ASSET(dark); ASSET(dog_2); ASSET(deer_2); ASSET(deer_4); ASSET(cat_2); ASSET(cat_4);
ASSET(dragon_2); ASSET(dragon_4); ASSET(fox_2); ASSET(fox_4); ASSET(bear_2); ASSET(bear_4);

enum { CYAN = 0x36e6ff, ORANGE = 0xff8a2b, GREEN = 0x4dffa6, VIOLET = 0xa06bff, YELLOW = 0xffd84a, RED = 0xff4a4a,
       WHITE = 0xffffff, TEXT = 0xc9cdf0, MUTED = 0x8f96c8, WARM = 0xffb27a, PANEL = 0x0d1026 };
#define SPRITE 128

/* 五個來源，順序就是右上角燈號的順序。座標是腳底位置，和 docs/mockup 相同。 */
typedef struct {
    const char *key, *name;
    const uint8_t *busy, *other;      /* other：出錯，或等主人回覆 */
    int bx, by, ox, oy;
    lv_obj_t *dot, *label, *actor;
    lv_image_dsc_t img;
    const uint8_t *shown;
} source_t;
static source_t src[] = {
    {"mac", "Mac", deer_2_bin, deer_4_bin, 334, 388, 334, 388},
    {"dgx", "DGX", cat_2_bin, cat_4_bin, 356, 268, 300, 268},
    {"hermes", "Hermes", dragon_2_bin, dragon_4_bin, 520, 196, 596, 352},
    {"codex", "Codex", bear_2_bin, bear_4_bin, 580, 356, 580, 356},
    {"claude", "Claude", fox_2_bin, fox_4_bin, 412, 418, 412, 418},
};
#define NSRC (int)(sizeof(src) / sizeof(src[0]))

static lv_image_dsc_t city_img, dark_img, dog_img;
static lv_obj_t *clock_label, *dark, *dog, *ticker, *ticker_label, *alert, *alert_title, *alert_sub, *modal, *panel;
static lv_obj_t *sign_dgx, *sign_backup, *sign_hermes, *sign_mac, *sign_shop;
static const char *open_card;         /* "dgx"、"mac"、"backup" 或 NULL */
static cJSON *latest;
static char acked[160];               /* 主人按過「知道了」的提醒 */
static unsigned turn;
static lv_obj_t *black;              /* 關螢幕時蓋住全部，也擋住叫醒的那一下 */
static void (*backlight)(bool on);
static bool slept_by_hand;           /* 主人自己關的，只有碰螢幕才會亮 */
#define AWAY_SEC (30 * 60)           /* 這麼久沒碰鍵盤滑鼠和螢幕，就自動關 */

static void image_dsc(lv_image_dsc_t *d, const uint8_t *data, int w, int h, bool alpha)
{
    *d = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC, .w = w, .h = h, .stride = w * 2,
        .cf = alpha ? LV_COLOR_FORMAT_RGB565A8 : LV_COLOR_FORMAT_RGB565}, .data = data, .data_size = w * h * (alpha ? 3 : 2)};
}
static const char *str(const cJSON *o, const char *k)
{
    const char *s = cJSON_GetStringValue(cJSON_GetObjectItem(o, k));
    return s ? s : "";
}
static double num(const cJSON *o, const char *k)
{
    const cJSON *n = cJSON_GetObjectItem(o, k);
    return cJSON_IsNumber(n) ? n->valuedouble : 0;
}
static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t bg, lv_opa_t opa)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(o, opa, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}
static void border(lv_obj_t *o, uint32_t col, int radius)
{
    lv_obj_set_style_border_color(o, lv_color_hex(col), 0);
    lv_obj_set_style_border_width(o, 2, 0);
    lv_obj_set_style_radius(o, radius, 0);
}
/* align：LEFT 時 x 是左緣，RIGHT 時 x 是離右緣的距離。y 是文字中線。 */
static lv_obj_t *text(lv_obj_t *parent, const char *s, int x, int y, const lv_font_t *f, uint32_t col, lv_align_t align)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, s);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(col), 0);
    lv_obj_align(l, align, align == LV_ALIGN_TOP_RIGHT ? -x : x, y - lv_font_get_line_height(f) / 2);
    return l;
}
#define L LV_ALIGN_TOP_LEFT
#define R LV_ALIGN_TOP_RIGHT

/* ---- 詳細資料小卡 ---- */
static void refresh_idle(void);
static void bar(int y, const char *name, double pct, const char *value, const char *extra, uint32_t col)
{
    pct = LV_CLAMP(0, pct, 100);
    text(panel, name, 24, y, F20, TEXT, L);
    lv_obj_t *b = box(panel, 100, y - 10, 220, 20, 0x1d2244, LV_OPA_COVER);
    lv_obj_set_style_radius(b, 5, 0);
    b = box(panel, 100, y - 10, LV_MAX(8, (int)(2.2 * pct)), 20, col, LV_OPA_COVER);
    lv_obj_set_style_radius(b, 5, 0);
    text(panel, value, 336, y, F20, WHITE, L);
    text(panel, extra, 24, y, F20, WARM, R);
}
static uint32_t backup_color(const cJSON *b)
{
    const char *s = str(b, "state");
    return !strcmp(s, "ok") ? GREEN : !strcmp(s, "wait") ? YELLOW : !strcmp(s, "error") ? RED : MUTED;
}
static void machine_card(const char *key)
{
    static lv_point_precise_t pts[60];
    const cJSON *d = cJSON_GetObjectItem(latest, key), *it;
    bool dgx = !strcmp(key, "dgx");
    uint32_t main_col = dgx ? ORANGE : YELLOW;
    char v[48], e[24];
    int y = 80;

    text(panel, dgx ? "DGX" : "Mac mini", 24, 32, F20, WHITE, L);
    if (!cJSON_GetObjectItem(d, "mem_total")) {
        text(panel, d ? str(d, "note") : "連不上 Mac mini", 24, 120, F20, RED, L);
        return;
    }
    if (dgx) {
        snprintf(v, sizeof v, "%.0f%%", num(d, "gpu"));
        snprintf(e, sizeof e, "%.0f°C", num(d, "gpu_temp"));
        bar(y, "GPU", num(d, "gpu"), v, e, ORANGE); y += 38;
    }
    snprintf(v, sizeof v, "%.0f%%", num(d, "cpu"));
    snprintf(e, sizeof e, "%.0f°C", num(d, "cpu_temp"));
    bar(y, "CPU", num(d, "cpu"), v, e, CYAN); y += 38;

    double used = num(d, "mem_used"), total = num(d, "mem_total");
    snprintf(v, sizeof v, "%.0f / %.0f GB", used / (1 << 30), total / (1 << 30));
    snprintf(e, sizeof e, "%.0f%%", 100 * used / total);
    bar(y, "記憶體", 100 * used / total, v, e, GREEN); y += 38;

    used = num(d, "disk_used"); total = num(d, "disk_total");
    if (total >= 1e12) snprintf(v, sizeof v, "%.1f / %.1f TB", used / 1e12, total / 1e12);
    else snprintf(v, sizeof v, "%.0f / %.0f GB", used / 1e9, total / 1e9);
    if (total <= 0) total = 1;
    snprintf(e, sizeof e, "%.0f%%", 100 * used / total);
    bar(y, "磁碟", 100 * used / total, v, e, VIOLET);

    const cJSON *b = cJSON_GetObjectItem(d, "backup");
    if (b) {
        text(panel, "備份", 24, 194, F20, TEXT, L);
        text(panel, str(b, "date"), 100, 194, F20, WHITE, L);
        text(panel, str(b, "note"), 24, 194, F20, backup_color(b), R);
    }
    text(panel, dgx ? "最近 5 分鐘 GPU" : "最近 5 分鐘 CPU", 24, 236, F16, MUTED, L);
    for (int i = 0; i < 3; i++) box(panel, 24, 256 + i * 33, 532, 1, 0x23284d, LV_OPA_COVER);
    const cJSON *hist = cJSON_GetObjectItem(d, "hist");
    int n = LV_MIN(cJSON_GetArraySize(hist), 60), i = 0;
    cJSON_ArrayForEach(it, hist) {
        if (i == n) break;
        pts[i].x = 532 * (60 - n + i) / 59;
        pts[i].y = 66 - 66 * it->valuedouble / 100;
        i++;
    }
    if (n > 1) {
        lv_obj_t *line = lv_line_create(panel);
        lv_line_set_points(line, pts, n);
        lv_obj_set_pos(line, 24, 256);
        lv_obj_set_style_line_color(line, lv_color_hex(main_col), 0);
        lv_obj_set_style_line_width(line, 3, 0);
    }
    text(panel, dgx ? "佔用記憶體" : "最忙的程式", 24, 354, F16, MUTED, L);
    y = 354;
    cJSON_ArrayForEach(it, cJSON_GetObjectItem(d, "procs")) {
        text(panel, str(it, "name"), 124, y, F20, 0xe6e9ff, L);
        text(panel, str(it, "value"), 24, y, F20, main_col, R);
        y += 30;
    }
}
static void backup_card(const cJSON *b)
{
    const cJSON *f;
    int i = 0;
    text(panel, "備份", 24, 34, F20, WHITE, L);
    text(panel, b ? str(b, "note") : "連不上 Mac mini", 70, 34, F20, backup_color(b), R);
    cJSON_ArrayForEach(f, cJSON_GetObjectItem(b, "files")) {
        bool bak = i % 2;
        int y = 98 + i * 56 + (i > 1 ? 14 : 0);
        if (i == 2) box(panel, 24, y - 36, 632, 1, 0x2c3158, LV_OPA_COVER);
        text(panel, str(f, "name"), 24, y, F20, bak ? MUTED : WHITE, L);
        text(panel, str(f, "time"), 96, y, F20, bak ? 0xaab0dc : backup_color(b), R);
        text(panel, str(f, "size"), 24, y, F20, WARM, R);
        i++;
    }
    text(panel, "每天 09:00 抓前一天的備份", 24, 334, F16, MUTED, L);
}
static void close_card(lv_event_t *e)
{
    (void)e;
    open_card = NULL;
    lv_obj_add_flag(modal, LV_OBJ_FLAG_HIDDEN);
    refresh_idle();
}
static void show_card(void)
{
    if (!open_card) return;
    lv_obj_clean(panel);
    const cJSON *b = cJSON_GetObjectItem(cJSON_GetObjectItem(latest, "mac"), "backup");
    bool files = !strcmp(open_card, "backup");
    lv_obj_set_pos(panel, files ? 60 : 110, files ? 33 : 13);
    lv_obj_set_size(panel, files ? 680 : 580, files ? 360 : 418);
    border(panel, files ? backup_color(b) : !strcmp(open_card, "dgx") ? ORANGE : YELLOW, 12);
    if (files) backup_card(b); else machine_card(open_card);
    lv_obj_t *x = box(panel, 0, 0, 64, 64, 0, LV_OPA_TRANSP);
    lv_obj_align(x, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_obj_add_event_cb(x, close_card, LV_EVENT_CLICKED, NULL);
    lv_obj_center(text(x, "×", 0, 0, F20, TEXT, L));
    lv_obj_remove_flag(modal, LV_OBJ_FLAG_HIDDEN);
}
static void open_cb(lv_event_t *e)
{
    open_card = lv_event_get_user_data(e);
    show_card();
    refresh_idle();
}

/* ---- 城市 ---- */
static lv_obj_t *sign(const char *s, int cx, int cy, uint32_t col, const char *card)
{
    lv_obj_t *o = box(lv_screen_active(), 0, 0, LV_SIZE_CONTENT, 30, 0x080a18, LV_OPA_90);
    border(o, col, 5);
    lv_obj_set_style_pad_hor(o, 10, 0);
    lv_obj_t *l = text(o, s, 0, 0, F20, WHITE, L);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_update_layout(o);
    lv_obj_set_pos(o, cx - lv_obj_get_width(o) / 2, cy - 15);
    if (card) {
        lv_obj_set_ext_click_area(o, 14);
        lv_obj_add_event_cb(o, open_cb, LV_EVENT_CLICKED, (void *)card);
    }
    return o;
}
static void hot_zone(int x, int y, int w, int h, const char *card)
{
    lv_obj_add_event_cb(box(lv_screen_active(), x, y, w, h, 0, LV_OPA_TRANSP), open_cb, LV_EVENT_CLICKED, (void *)card);
}
static void bob(void *o, int32_t v) { lv_obj_set_style_translate_y(o, v, 0); }
static lv_obj_t *actor(void)
{
    lv_obj_t *o = lv_image_create(lv_screen_active());
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, o);
    lv_anim_set_exec_cb(&a, bob);
    lv_anim_set_values(&a, 0, -4);
    lv_anim_set_duration(&a, 900);
    lv_anim_set_playback_duration(&a, 900);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_start(&a);
    return o;
}
static void place(lv_obj_t *o, int x, int y) { lv_obj_set_pos(o, x - SPRITE / 2, y - SPRITE * 9 / 10); }
static void visible(lv_obj_t *o, bool on)
{
    if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
/* 出錯、開著小卡或關螢幕時，城市停下來 */
static void refresh_idle(void)
{
    const cJSON *b = cJSON_GetObjectItem(cJSON_GetObjectItem(latest, "mac"), "backup");
    bool quiet = lv_obj_has_flag(alert, LV_OBJ_FLAG_HIDDEN) && lv_obj_has_flag(modal, LV_OBJ_FLAG_HIDDEN)
        && lv_obj_has_flag(black, LV_OBJ_FLAG_HIDDEN);
    portal_idle_run(latest && quiet, !strcmp(str(b, "state"), "ok"));
}
static void ack_cb(lv_event_t *e)
{
    (void)e;
    strlcpy(acked, lv_label_get_text(alert_title), sizeof acked);
    visible(alert, false);
    visible(dog, false);
    refresh_idle();
}
static void screen_on(bool on)
{
    if (on == lv_obj_has_flag(black, LV_OBJ_FLAG_HIDDEN)) return;
    visible(black, !on);
    refresh_idle();
    if (backlight) backlight(on);
}
static void sleep_cb(lv_event_t *e)
{
    (void)e;
    slept_by_hand = true;
    screen_on(false);
}
static void wake_cb(lv_event_t *e)
{
    (void)e;
    slept_by_hand = false;
    screen_on(true);
}
static void clock_tick(lv_timer_t *t)
{
    (void)t;
    char s[24] = "----/--/--  --:--";
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    if (tm.tm_year > 120) strftime(s, sizeof s, "%Y/%m/%d  %H:%M", &tm);
    if (strcmp(s, lv_label_get_text(clock_label))) lv_label_set_text(clock_label, s);
}

void portal_ui_create(void (*set_backlight)(bool on))
{
    backlight = set_backlight;
    lv_obj_t *scr = lv_screen_active();
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    image_dsc(&city_img, city_bin, 800, 480, false);
    image_dsc(&dark_img, dark_bin, 128, 130, false);
    image_dsc(&dog_img, dog_2_bin, SPRITE, SPRITE, true);
    lv_image_set_src(lv_image_create(scr), &city_img);
    dark = lv_image_create(scr);
    lv_image_set_src(dark, &dark_img);
    lv_obj_set_pos(dark, 424, 272);
    portal_idle_create();

    hot_zone(292, 45, 130, 195, "dgx");
    hot_zone(445, 95, 72, 170, "backup");
    hot_zone(245, 285, 88, 90, "mac");
    sign_dgx = sign("DGX", 238, 96, ORANGE, "dgx");
    sign_backup = sign("備份", 480, 76, MUTED, "backup");
    sign_hermes = sign("Hermes", 704, 180, CYAN, NULL);
    sign_mac = sign("Mac mini", 188, 366, YELLOW, "mac");
    sign_shop = sign("工坊", 664, 372, ORANGE, NULL);

    /* 由遠到近，近的蓋住遠的 */
    static const int order[] = {2, 1, 3, 0, 4};
    for (int i = 0; i < NSRC; i++) src[order[i]].actor = actor();
    dog = actor();
    lv_image_set_src(dog, &dog_img);
    place(dog, 412, 350);

    lv_obj_t *top = box(scr, 0, 0, 800, 33, 0x070817, LV_OPA_80);
    text(top, "BOWWOW PORTAL", 14, 16, F16, CYAN, L);
    clock_label = text(top, "", 225, 16, F20, 0xe6e9ff, L);
    int x = 14;
    for (int i = NSRC - 1; i >= 0; i--) {
        src[i].label = text(top, src[i].name, x, 16, F16, MUTED, R);
        lv_obj_update_layout(src[i].label);
        x += lv_obj_get_width(src[i].label) + 7;
        src[i].dot = box(top, 800 - x - 10, 11, 10, 10, 0x2c3158, LV_OPA_COVER);
        lv_obj_set_style_radius(src[i].dot, 5, 0);
        x += 10 + 13;
    }

    ticker = box(scr, 500, 440, 288, 30, 0x070817, LV_OPA_80);
    lv_obj_set_style_radius(ticker, 6, 0);
    lv_obj_set_style_radius(box(ticker, 11, 11, 9, 9, VIOLET, LV_OPA_COVER), 5, 0);
    ticker_label = text(ticker, "", 32, 15, F16, 0xe6e9ff, L);
    lv_obj_set_width(ticker_label, 246);
    lv_label_set_long_mode(ticker_label, LV_LABEL_LONG_DOT);
    lv_obj_set_height(ticker_label, lv_font_get_line_height(F16));

    lv_obj_t *off = box(scr, 12, 434, 92, 36, 0x12163a, LV_OPA_90);
    border(off, 0x4a5080, 8);
    lv_obj_set_ext_click_area(off, 10);
    lv_obj_add_event_cb(off, sleep_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_center(text(off, "關螢幕", 0, 0, F16, TEXT, L));

    alert = box(scr, 12, 394, 776, 76, 0x0a0d24, LV_OPA_COVER);
    border(alert, RED, 12);
    alert_title = text(alert, "", 20, 25, F20, WHITE, L);
    alert_sub = text(alert, "", 20, 53, F16, 0xaab0dc, L);
    lv_obj_t *ok = box(alert, 636, 9, 126, 54, 0x12163a, LV_OPA_COVER);
    border(ok, MUTED, 10);
    lv_obj_add_event_cb(ok, ack_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_center(text(ok, "知道了", 0, 0, F20, WHITE, L));

    modal = box(scr, 0, 33, 800, 447, 0x04050d, LV_OPA_80);
    lv_obj_add_event_cb(modal, close_card, LV_EVENT_CLICKED, NULL);
    panel = box(modal, 0, 0, 10, 10, PANEL, LV_OPA_COVER);
    visible(modal, false);

    black = box(scr, 0, 0, 800, 480, 0, LV_OPA_COVER);
    lv_obj_add_event_cb(black, wake_cb, LV_EVENT_CLICKED, NULL);
    visible(black, false);

    lv_timer_create(clock_tick, 1000, NULL);
    clock_tick(NULL);
    portal_ui_update(NULL);
}

void portal_ui_update(const char *json)
{
    cJSON *next = json ? cJSON_Parse(json) : NULL;
    cJSON_Delete(latest);
    latest = next;
    const cJSON *first = cJSON_GetArrayItem(cJSON_GetObjectItem(latest, "alerts"), 0);
    if (!first) acked[0] = 0;         /* 修好了，下次再出錯要重新提醒 */
    bool alerting = first && strcmp(acked, str(first, "title"));
    const source_t *busy[NSRC];
    int nbusy = 0;
    bool shop = false;

    for (int i = 0; i < NSRC; i++) {
        source_t *s = &src[i];
        const cJSON *d = cJSON_GetObjectItem(latest, s->key);
        bool err = !strcmp(str(d, "state"), "error"), on = !strcmp(str(d, "state"), "busy");
        bool waiting = on && !strcmp(str(d, "note"), "等您回覆");
        lv_obj_set_style_bg_color(s->dot, lv_color_hex(err ? RED : on ? GREEN : 0x2c3158), 0);
        lv_obj_set_style_text_color(s->label, lv_color_hex(err || on ? WHITE : 0x6a70a0), 0);
        if (i >= 3) shop |= on;
        if (on) busy[nbusy++] = s;

        /* 有提醒時，街上只留小白和出事的那一位 */
        visible(s->actor, alerting ? !strcmp(str(first, "who"), s->key) : err || on);
        const uint8_t *want = err || waiting ? s->other : s->busy;
        if ((err || on) && s->shown != want) {
            image_dsc(&s->img, want, SPRITE, SPRITE, true);
            lv_image_set_src(s->actor, &s->img);
            lv_obj_invalidate(s->actor);
            s->shown = want;
        }
        place(s->actor, err ? s->ox : s->bx, err ? s->oy : s->by);
    }
    visible(dark, !shop);
    visible(sign_shop, shop);
    const cJSON *b = cJSON_GetObjectItem(cJSON_GetObjectItem(latest, "mac"), "backup");
    lv_obj_set_style_border_color(sign_backup, lv_color_hex(backup_color(b)), 0);
    const char *hs = str(cJSON_GetObjectItem(latest, "hermes"), "state"), *ds = str(cJSON_GetObjectItem(latest, "dgx"), "state");
    lv_obj_set_style_border_color(sign_hermes, lv_color_hex(!strcmp(hs, "error") ? RED : CYAN), 0);
    lv_obj_set_style_border_color(sign_dgx, lv_color_hex(!strcmp(ds, "error") ? RED : ORANGE), 0);

    visible(dog, alerting);
    visible(alert, alerting);
    if (alerting) {
        lv_label_set_text(alert_title, str(first, "title"));
        lv_label_set_text(alert_sub, str(first, "sub"));
    }
    visible(ticker, !alerting && (nbusy || !latest));
    if (!latest) {
        lv_label_set_text(ticker_label, "連不上 Mac mini，重試中");
    } else if (nbusy) {
        const source_t *s = busy[turn++ % nbusy];
        const char *note = str(cJSON_GetObjectItem(latest, s->key), "note");
        lv_label_set_text_fmt(ticker_label, "%s　%s", s->name, *note ? note : "運作中");
    }
    show_card();
    refresh_idle();
    /* 連不上 Mac mini 時不知道主人在不在，維持原樣 */
    const cJSON *away = cJSON_GetObjectItem(cJSON_GetObjectItem(latest, "mac"), "away");
    if (cJSON_IsNumber(away) && !slept_by_hand) {
        double quiet = LV_MIN(away->valuedouble, lv_display_get_inactive_time(NULL) / 1000);
        screen_on(alerting || quiet < AWAY_SEC);
    }
}
