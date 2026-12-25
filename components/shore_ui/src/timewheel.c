// SPDX-License-Identifier: MIT
#include "internal.h"
#include "shore_targets.h"
#include <stdlib.h>

enum { NONE, HOUR, MINUTE, CANCEL, ACCEPT };
struct shore_timewheel {
    lv_obj_t *obj;
    shore_skin_t skin;
    shore_timewheel_config_t cfg;
    int contact, start_x, start_y, start_minute, tap;
    bool minutes, moved;
};
typedef struct {
    int w, h, x[2], y, pitch, rows, cell, band;
    int bx[2], by[2], bw, bh;
    bool round, wide;
} layout_t;

static layout_t layout(const shore_timewheel_t *m)
{
    layout_t a = {0};
    int w = a.w = lv_obj_get_width(m->obj), h = a.h = lv_obj_get_height(m->obj);
    a.round = m->cfg.shape == SHORE_ROUND;
    a.wide = !a.round && w * 10 >= h * 15;
    bool tall = !a.round && h * 10 >= w * 13;
    a.rows = tall ? 5 : 3;
    if (a.wide) {
        a.x[0] = w * 21 / 100;
        a.x[1] = w * 54 / 100;
        a.cell = w * 30 / 100;
        a.y = h / 2;
        a.pitch = h * 31 / 100;
        a.bx[0] = a.bx[1] = w * 85 / 100;
        a.by[0] = h * 69 / 100;
        a.by[1] = h * 31 / 100;
        a.bw = smin(w * 20 / 100, h * 42 / 100);
        a.bh = h * 29 / 100;
    } else {
        a.x[0] = w * (a.round ? 33 : 28) / 100;
        a.x[1] = w - a.x[0];
        a.cell = w * (a.round ? 29 : 38) / 100;
        a.y = h * (a.round ? 41 : tall ? 40 : 37) / 100;
        a.pitch = h * (a.round ? 21 : tall ? 15 : 24) / 100;
        a.bx[0] = w * (a.round ? 36 : 28) / 100;
        a.bx[1] = w - a.bx[0];
        a.by[0] = a.by[1] = h * (a.round ? 81 : tall ? 87 : 85) / 100;
        a.bw = w * (a.round ? 22 : 38) / 100;
        a.bh = a.round ? a.bw : smin(h * (tall ? 15 : 21) / 100, w * 28 / 100);
    }
    a.band = smin(a.pitch * 114 / 100, a.cell);
    return a;
}
static bool fits(layout_t a)
{
    return a.w >= 128 && a.h >= 128 && (!a.round || a.w == a.h);
}
bool shore_timewheel_geometry(const shore_timewheel_t *m, shore_timewheel_geometry_t *out)
{
    if (!m || !out)
        return false;
    layout_t a = layout(m);
    if (!fits(a))
        return false;
    *out = (shore_timewheel_geometry_t){{a.x[0], a.y},      {a.x[1], a.y}, {a.bx[0], a.by[0]},
                                        {a.bx[1], a.by[1]}, a.pitch,       a.rows,
                                        m->minutes};
    return true;
}
static int wrap(int v, int n)
{
    v %= n;
    return v < 0 ? v + n : v;
}
static int shift(int minute, bool minutes, int delta, int step)
{
    if (minutes)
        return minute / 60 * 60 + wrap(minute % 60 + delta * step, 60);
    return wrap(minute / 60 + delta, 24) * 60 + minute % 60;
}
static void damage(shore_timewheel_t *m, int col)
{
    layout_t a = layout(m);
    if (!fits(a))
        return;
    lv_area_t b;
    lv_obj_get_coords(m->obj, &b);
    int x = b.x1 + a.x[col], y = b.y1 + a.y, half = a.cell / 2 + 3, ry = a.pitch * (a.rows / 2 + 1);
    lv_area_t rect = {x - half, y - ry, x + half, y + ry};
    lv_obj_invalidate_area(m->obj, &rect);
}
static void focus(shore_timewheel_t *m, bool minutes)
{
    if (m->minutes == minutes)
        return;
    m->minutes = minutes;
    damage(m, 0);
    damage(m, 1);
}
static void change(shore_timewheel_t *m, int minute, bool notify)
{
    int old = m->cfg.minute;
    if (old == minute)
        return;
    m->cfg.minute = minute;
    if (old / 60 != minute / 60)
        damage(m, 0);
    if (old % 60 != minute % 60)
        damage(m, 1);
    if (notify)
        lv_obj_send_event(m->obj, LV_EVENT_VALUE_CHANGED, NULL);
}
static void digits(paint_t p, int x, int y, int n, int size, int width, uint32_t ink)
{
    char text[] = {(char)('0' + n / 10), (char)('0' + n % 10), 0};
    while (size > 12 && shore_twidth(size, text) > width)
        size -= 2;
    shore_label(p, x, y, size, 0, ink, text);
}
static void draw(shore_timewheel_t *m, lv_event_t *ev)
{
    layout_t a = layout(m);
    if (!fits(a))
        return;
    paint_t p = shore_paint(ev);
    const shore_colors_t *c = shore_skin_colors(&m->skin, m->cfg.theme);
    int dot = smax(2, a.band / 23);
    for (int col = 0; col < 2; col++) {
        int x = a.x[col], y = a.y, rad = a.band / 4;
        bool active = (bool)col == m->minutes;
        uint32_t ink = active ? c->line : c->text;
        shore_box(p, x - a.cell / 2, y - a.band / 2, a.cell, a.band, rad, ink, active ? 40 : 19);
        int dash = smax(2, a.band / 24);
        if (active)
            shore_box(p, x - a.cell / 8, y + a.band * 39 / 100, a.cell / 4, dash, dash, c->line,
                      255);
        for (int row = -a.rows / 2; row <= a.rows / 2; row++) {
            int t = shift(m->cfg.minute, col, row, m->cfg.step);
            int size = row == 0 ? a.band * 71 / 100 : a.pitch * (abs(row) == 1 ? 46 : 34) / 100;
            digits(p, x, y + row * a.pitch, col ? t % 60 : t / 60, size, a.cell * 86 / 100,
                   row == 0        ? ink
                   : abs(row) == 1 ? c->secondary
                                   : c->falling);
        }
    }
    for (int sign = -1; sign <= 1; sign += 2)
        shore_disc(p, (a.x[0] + a.x[1]) / 2, a.y + sign * a.band / 8, dot, c->marker, 255);
    for (int i = 0; i < 2; i++) {
        int x = a.bx[i], y = a.by[i], r = smin(a.bw, a.bh) / 5, l = smax(2, r / 3);
        bool pressed = m->contact == CANCEL + i;
        uint32_t ink = i ? c->panel : c->text;
        shore_box(p, x - a.bw / 2, y - a.bh / 2, a.bw, a.bh, a.bh / 2, i ? c->line : c->text,
                  i ? (pressed ? 185 : 255) : (pressed ? 65 : 27));
        if (i) {
            shore_stroke(p, x - r, y, x - r / 4, y + r * 3 / 4, l, ink, 255);
            shore_stroke(p, x - r / 4, y + r * 3 / 4, x + r, y - r * 2 / 3, l, ink, 255);
        } else {
            r = r * 4 / 5;
            shore_stroke(p, x - r, y - r, x + r, y + r, l, ink, 255);
            shore_stroke(p, x - r, y + r, x + r, y - r, l, ink, 255);
        }
    }
}
static int hit(layout_t a, int x, int y)
{
    if (x < 0 || y < 0 || x >= a.w || y >= a.h)
        return NONE;
    if (a.round) {
        int dx = x - a.w / 2, dy = y - a.h / 2;
        if (dx * dx + dy * dy > a.w * a.w / 4)
            return NONE;
    }
    for (int i = 0; i < 2; i++)
        if (abs(x - a.bx[i]) <= a.bw / 2 && abs(y - a.by[i]) <= a.bh / 2)
            return CANCEL + i;
    if (abs(y - a.y) > a.pitch * a.rows / 2)
        return NONE;
    for (int i = 0; i < 2; i++)
        if (abs(x - a.x[i]) <= a.cell / 2)
            return HOUR + i;
    return NONE;
}
size_t shore_timewheel_target_row(const shore_timewheel_t *m, int y, uint8_t *row, size_t capacity)
{
    if (!m || !row)
        return 0;
    layout_t a = layout(m);
    if (!fits(a) || y < 0 || y >= a.h || capacity < (size_t)a.w)
        return 0;
    static const uint8_t ids[] = {SHORE_TARGET_NONE, SHORE_TARGET_HOUR, SHORE_TARGET_MINUTE,
                                  SHORE_TARGET_CANCEL, SHORE_TARGET_ACCEPT};
    for (int x = 0; x < a.w; ++x)
        row[x] = ids[hit(a, x, y)];
    return (size_t)a.w;
}
void shore_timewheel_cancel_touch(shore_timewheel_t *m)
{
    if (!m)
        return;
    if (m->contact >= CANCEL)
        lv_obj_invalidate(m->obj);
    m->contact = NONE;
}
static int nearest(int distance, int stride)
{
    int result = (abs(distance) + stride / 2) / stride;
    return distance < 0 ? -result : result;
}
static void pointer(shore_timewheel_t *m, lv_event_t *ev)
{
    lv_indev_t *dev = lv_event_get_indev(ev);
    layout_t a = layout(m);
    if (!fits(a) || !dev || lv_indev_get_type(dev) != LV_INDEV_TYPE_POINTER)
        return;
    lv_area_t b;
    lv_point_t pt;
    lv_obj_get_coords(m->obj, &b);
    lv_indev_get_point(dev, &pt);
    int x = pt.x - b.x1, y = pt.y - b.y1;
    lv_event_code_t code = lv_event_get_code(ev);
    if (code == LV_EVENT_PRESSED) {
        int part = m->contact = hit(a, x, y);
        m->start_x = x;
        m->start_y = y;
        m->start_minute = m->cfg.minute;
        m->tap = bound(nearest(y - a.y, a.pitch), -a.rows / 2, a.rows / 2);
        m->moved = false;
        if (part >= CANCEL)
            lv_obj_invalidate(m->obj);
        else if (part)
            focus(m, part == MINUTE);
        return;
    }
    int part = m->contact;
    if (!part)
        return;
    int dy = m->start_y - y, dx = x - m->start_x, slop = bound(a.pitch / 6, 4, 14);
    bool release = code == LV_EVENT_RELEASED;
    if (part >= CANCEL) {
        if (hit(a, x, y) != part || abs(dx) > slop || abs(dy) > slop)
            shore_timewheel_cancel_touch(m);
        else if (release) {
            shore_timewheel_cancel_touch(m);
            lv_obj_send_event(m->obj, part == ACCEPT ? LV_EVENT_READY : LV_EVENT_CANCEL, NULL);
        }
        return;
    }
    if (abs(dx) > slop || abs(dy) > slop)
        m->moved = true;
    if (release)
        m->contact = NONE;
    if (!m->moved && (!release || hit(a, x, y) != part))
        return;
    int delta = m->moved ? nearest(dy, smax(10, a.pitch / 2)) : m->tap;
    change(m, shift(m->start_minute, part == MINUTE, delta, m->cfg.step), true);
}
static void key(shore_timewheel_t *m, uint32_t k)
{
    shore_timewheel_cancel_touch(m);
    if (k == LV_KEY_LEFT || k == LV_KEY_RIGHT)
        focus(m, k == LV_KEY_RIGHT);
    else if (k == LV_KEY_UP || k == LV_KEY_DOWN)
        change(m, shift(m->cfg.minute, m->minutes, k == LV_KEY_UP ? 1 : -1, m->cfg.step), true);
    else if (k == LV_KEY_ENTER || k == LV_KEY_ESC)
        lv_obj_send_event(m->obj, k == LV_KEY_ENTER ? LV_EVENT_READY : LV_EVENT_CANCEL, NULL);
}
static void event(lv_event_t *ev)
{
    shore_timewheel_t *m = lv_event_get_user_data(ev);
    switch (lv_event_get_code(ev)) {
    case LV_EVENT_DRAW_MAIN:
        draw(m, ev);
        break;
    case LV_EVENT_SIZE_CHANGED:
    case LV_EVENT_PRESS_LOST:
        shore_timewheel_cancel_touch(m);
        break;
    case LV_EVENT_PRESSED:
    case LV_EVENT_PRESSING:
    case LV_EVENT_RELEASED:
        pointer(m, ev);
        break;
    case LV_EVENT_KEY:
        key(m, lv_event_get_key(ev));
        break;
    case LV_EVENT_DELETE:
        free(m);
        break;
    default:
        break;
    }
}
static bool valid(const shore_timewheel_config_t *c)
{
    return c && (unsigned)c->shape <= SHORE_ROUND && (unsigned)c->theme <= SHORE_OLED &&
           c->minute < 1440 && c->step && c->step <= 30 && 60 % c->step == 0 &&
           c->minute % c->step == 0;
}
bool shore_timewheel_configure(shore_timewheel_t *m, const shore_timewheel_config_t *c)
{
    if (!m || !valid(c))
        return false;
    shore_timewheel_cancel_touch(m);
    m->cfg = *c;
    m->minutes = false;
    lv_obj_set_style_bg_color(m->obj, lv_color_hex(shore_skin_colors(&m->skin, c->theme)->panel),
                              0);
    lv_obj_invalidate(m->obj);
    return true;
}
shore_timewheel_t *shore_timewheel_create(lv_obj_t *parent, const shore_timewheel_config_t *config)
{
    shore_timewheel_config_t c = SHORE_TIMEWHEEL_DEFAULT;
    if (config)
        c = *config;
    if (!parent || !valid(&c))
        return NULL;
    shore_timewheel_t *m = calloc(1, sizeof *m);
    if (!m)
        return NULL;
    m->obj = shore_base(parent);
    if (!m->obj) {
        free(m);
        return NULL;
    }
    if (!lv_obj_add_event_cb(m->obj, event, LV_EVENT_ALL, m)) {
        lv_obj_delete(m->obj);
        free(m);
        return NULL;
    }
    lv_obj_set_style_bg_opa(m->obj, LV_OPA_COVER, 0);
    shore_timewheel_configure(m, &c);
    return m;
}
lv_obj_t *shore_timewheel_object(shore_timewheel_t *m)
{
    return m ? m->obj : NULL;
}
bool shore_timewheel_read(const shore_timewheel_t *m, shore_timewheel_config_t *out)
{
    if (!m || !out)
        return false;
    *out = m->cfg;
    return true;
}
bool shore_timewheel_set(shore_timewheel_t *m, unsigned minute)
{
    if (!m || minute >= 1440 || minute % m->cfg.step)
        return false;
    shore_timewheel_cancel_touch(m);
    change(m, minute, false);
    return true;
}
bool shore_timewheel_palette(shore_timewheel_t *m, const shore_palette_t *p)
{
    return m && shore_skin_set(&m->skin, m->obj, m->cfg.theme, p);
}
