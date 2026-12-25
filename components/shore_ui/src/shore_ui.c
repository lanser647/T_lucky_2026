// SPDX-License-Identifier: MIT
#include "internal.h"
#include "shore_targets.h"
#include <stdlib.h>
#include <stdio.h>

typedef struct {
    int w, h, sw, sh, px, py, pw, ph, margin, font, top, stats;
    bool round, split, compact, tiny, top_bar;
    int min_target;
    int tx, ty, tw, tf, divider, bayx, bayw, clock_size;
} layout_t;
typedef enum { HIT_NONE, HIT_BAY, HIT_PLAY, HIT_SPEED, HIT_SCENE, HIT_STATS, HIT_WAKE, HIT_THEME, HIT_NOW } hit_t;
struct shore_ui {
    shore_skin_t skin;
    lv_obj_t *root;
    shore_scene_t *scene;
    shore_timeline_t *chart;
    shore_timewheel_t *wheel;
    lv_timer_t *timer;
    shore_config_t cfg;
    layout_t l;
    unsigned phase, last_tick, fraction;
    int start_x, start_y;
    hit_t pressed;
    bool following, invalid_time;
    bool moved, hidden, tile, asleep, editing, large_touch;
    uint32_t idle_since;
};
static unsigned normalized(unsigned t, unsigned b)
{
    return (unsigned)bound(shore_level_cm(t, b) * 1000 / 312, 0, 1000);
}
static void sync_widgets(shore_ui_t *s, bool series)
{
    shore_config_t c = s->cfg;
    if (series) {
        uint16_t data[97];
        for (int i = 0; i <= 96; i++)
            data[i] = (uint16_t)normalized(i * 15, c.bay);
        shore_timeline_data(s->chart, data, 97);
    }
    shore_scene_set(s->scene, c.minute, normalized(c.minute, c.bay), c.bay, s->phase);
    shore_timeline_seek(s->chart, (c.minute * 1000 + 719) / 1439);
    lv_obj_invalidate(s->root);
}
static void place(shore_ui_t *s)
{
    int w = lv_obj_get_width(s->root), h = lv_obj_get_height(s->root);
    if (w < 1 || h < 1)
        return;
    if (s->tile) {
        lv_obj_set_size(shore_scene_object(s->scene), w, h);
        shore_scene_round(s->scene, s->cfg.shape == SHORE_ROUND);
        lv_obj_set_hidden(shore_timeline_object(s->chart), true);
        return;
    }
    bool round = s->cfg.shape == SHORE_ROUND;
    bool split = !round && w >= 256 && w * 10 >= h * 19;
    if (s->cfg.panorama)
        split = false;
    int scene_percent = round ? (h < 160 ? 51 : 56) : (w < h ? 55 : 54);
    int sw = split ? w * 51 / 100 : w;
    int sh = (split || s->cfg.panorama) ? h : h * scene_percent / 100;
    // A small circle cannot stack two button rows, a scene, a reading
    // and a chart. Share the top chord and leave the lower arc to the plot.
    bool large = s->large_touch && w >= 128 && h >= 128;
    bool top_bar = large && round && h < 230;
    int target = !large ? 0 : top_bar ? bound((h - 30) / 4, 24, 32) : 32;
    int arc = top_bar ? bound(h / 14, 7, 16) : round ? 38 : 0;
    if (large && !split && !s->cfg.panorama) {
        int available = h - 2 * target - arc;
        sh = top_bar && h < 160 ? available : smin(sh, available);
    }
    int px = split ? sw : 0, py = split ? 0 : sh, pw = w - px, ph = h - py;
    int f = bound(smin(sw / 22, sh / 8), 12, 26);
    if (round)
        f = bound(w / 19, 12, 26);
    int margin = smax(7, sw / 20), top = round ? smax(15, h * 12 / 100) : smax(14, sh / 6);
    if (s->cfg.panorama && !round)
        top = bound(sh / 9, 17, f * 2);
    bool compact = pw < 218, tiny = (compact && ph < 110);
    int row = round     ? smax(21, ph * 31 / 100)
              : tiny    ? smax(24, ph * 37 / 100)
              : compact ? ph * 41 / 100
                        : ph * 39 / 100;
    int pad = round ? w * 17 / 100 : smax(pw / 70, 3);
    if (large && !s->cfg.panorama) {
        row = smax(row, target);
        if (top_bar)
            pad = w / 4;
    }
    layout_t *l = &s->l;
    *l = (layout_t){.w = w,
                    .h = h,
                    .sw = sw,
                    .sh = sh,
                    .px = px,
                    .py = py,
                    .pw = pw,
                    .ph = ph,
                    .margin = margin,
                    .font = f,
                    .top = top,
                    .stats = row,
                    .round = round,
                    .top_bar = top_bar,
                    .min_target = target,
                    .split = split,
                    .compact = compact,
                    .tiny = tiny};
    int size = round ? w / 7 : smin(sw * (w < h ? 14 : 12) / 100, sh * 33 / 100);
    if (s->cfg.panorama)
        size = round ? w / 5 : smin(sw * 15 / 100, sh * 25 / 100);
    // Measure only on resize. LVGL may draw a single frame in many horizontal strips.
    int available = sw * (round ? 41 : 36) / 100;
    while (size > 12 && shore_twidth(size, "00:00") > available)
        size--;
    l->clock_size = size;
    l->tf = bound(f - 2, 12, 22);
    l->tw = smax(52, l->tf * 5);
    l->tx = round ? (w - l->tw) / 2 : sw - margin - l->tw;
    l->ty = round ? h - smax(16, h / 10) : top;
    l->divider = l->tx + l->tw * 2 / 5;
    l->bayw = 5 * f + f / 2;
    l->bayx = round ? (w - l->bayw) / 2 : margin;
    if (large) {
        int play = smax(target, l->tw * 2 / 5);
        l->tw = play + 3 * l->tf;
        l->tx = round ? (w - l->tw) / 2 : smax(55, sw - margin - l->tw);
        if (top_bar) {
            l->top = l->ty = smax(32, h * 23 / 100);
            l->bayw = 48;
            l->bayx = (w - l->bayw - l->tw) / 2;
            l->tx = l->bayx + l->bayw;
        }
        l->divider = l->tx + play;
    }
    if (!round && l->bayx + l->bayw >= l->tx) {
        l->bayx = 4;
        l->bayw = l->tx - 6;
    }
    s->pressed = HIT_NONE;
    lv_obj_set_size(shore_scene_object(s->scene), sw, sh);
    shore_scene_round(s->scene, round);
    lv_obj_t *g = shore_timeline_object(s->chart);
    lv_obj_set_hidden(g, s->cfg.panorama);
    if (!s->cfg.panorama) {
        int gap = round ? h - l->ty + smax(10, l->tf * 4 / 5) + 2 : smax(4, ph / 12);
        if (large)
            gap = smin(top_bar ? arc : smax(gap, arc), ph - row - target);
        int height = ph - row - gap;
        if (round && height < 18) {
            l->stats = row = smax(17, row - (18 - height));
            height = ph - row - gap;
        }
        lv_obj_set_pos(g, px + pad, py + row);
        lv_obj_set_size(g, pw - 2 * pad, smax(12, height));
        shore_timeline_ticks(s->chart, !round && height >= 39);
    }
}
static void update(lv_timer_t *timer)
{
    shore_ui_t *s = lv_timer_get_user_data(timer);
    uint32_t now = lv_tick_get(), dt = now - s->last_tick;
    s->last_tick = now;
    if (!s->cfg.playing)
        return;
    if (s->cfg.panorama && !s->hidden && s->pressed == HIT_NONE && now - s->idle_since >= 3000) {
        s->hidden = true;
        lv_obj_invalidate(s->root);
    }
    if (!s->cfg.still)
        s->phase++;
    if (s->following) {
        shore_scene_set(s->scene, s->cfg.minute, normalized(s->cfg.minute, s->cfg.bay),
                        s->cfg.bay, s->phase);
        return;
    }
    uint64_t elapsed = s->fraction + (uint64_t)dt * s->cfg.speed;
    s->fraction = elapsed % 60000;
    unsigned m = (s->cfg.minute + elapsed / 60000) % 1440;
    if (m != s->cfg.minute) {
        s->cfg.minute = m;
        sync_widgets(s, false);
    } else {
        if (!s->cfg.still)
            shore_scene_set(s->scene, m, normalized(m, s->cfg.bay), s->cfg.bay, s->phase);
    }
}
static void clock_text(char *text, int m)
{
    unsigned t = (unsigned)m % 1440;
    snprintf(text, 8, "%02u:%02u", t / 60, t % 60);
}
static void arrow(paint_t p, int x, int y, int r, uint32_t color, bool down)
{
    int a = smax(2, r / 2), b = smax(2, r / 4);
    if (down) {
        shore_stroke(p, x - a, y - b, x, y + b, 2, color, 255);
        shore_stroke(p, x, y + b, x + a, y - b, 2, color, 255);
    } else {
        shore_stroke(p, x - b, y - a, x + b, y, 2, color, 255);
        shore_stroke(p, x + b, y, x - b, y + a, 2, color, 255);
    }
}
static void transport(paint_t p, const shore_ui_t *s)
{
    const layout_t *l = &s->l;
    const shore_colors_t *c = shore_skin_colors(&s->skin, s->cfg.theme);
    int f = l->tf, x = l->tx, y = l->ty, w = l->tw, r = smax(10, f * 4 / 5);
    int cx = (l->divider + x) / 2, a = f * 2 / 5, b = smax(2, f / 5);
    bool on_panel = l->round && !l->top_bar && !s->cfg.panorama;
    shore_box(p, x, y - r, w, 2 * r, 2 * r, on_panel ? c->control : 0x101932, on_panel ? 255 : 195);
    uint32_t play_ink = on_panel && s->skin.active ? c->text : PAPER;
    uint32_t play_accent = on_panel && s->skin.active ? c->line : SURF;
    if (s->pressed == HIT_PLAY || s->pressed == HIT_SPEED) {
        int left = s->pressed == HIT_PLAY ? x : l->divider;
        int right = s->pressed == HIT_PLAY ? l->divider : x + w;
        shore_box(p, left + 1, y - r + 1, right - left - 2, 2 * r - 2, r, play_accent, 95);
    }
    shore_box(p, l->divider, y - r / 2, 1, r, 0, play_ink, 100);
    if (s->cfg.playing) {
        shore_box(p, cx - b - 1, y - a, b, a * 2, 1, play_ink, 255);
        shore_box(p, cx + 1, y - a, b, a * 2, 1, play_ink, 255);
    } else {
        for (int i = -a; i <= a; i++)
            shore_box(p, cx - a / 2, y + i, (a - abs(i)) * 3 / 2 + 1, 1, 0, play_accent, 255);
    }
    char speed[12];
    snprintf(speed, sizeof speed, "%u×", (unsigned)s->cfg.speed);
    shore_label(p, (l->divider + x + w) / 2, y, f, 0, play_ink, speed);
}

static int return_top(const shore_ui_t *s)
{
    return s->cfg.panorama ? 202 : 148;
}

static void hero(paint_t p, const shore_ui_t *s)
{
    static const char *names[] = {"潭影湾", "闻风港", "静月岛"};
    const layout_t l = s->l;
    bool short_name = l.bayw < 5 * l.font + 4 || (!l.round && l.sw < 146);
    int f = l.font, x = l.bayx + f / 2, y = l.top, r = smax(3, f / 3);
    if (!s->hidden && l.top_bar) {
        // Keep the name legible against the sun on the small circular crop.
        shore_box(p, l.bayx, y - 10, l.bayw - 3, 20, 10,
                  s->pressed == HIT_BAY ? 0x00665e : 0x101932, 208);
        shore_label(p, l.bayx + (l.bayw - 3) / 2, y, 12, 0, PAPER, names[s->cfg.bay]);
    } else if (!s->hidden) {
        if (s->pressed == HIT_BAY)
            shore_box(p, l.bayx - 3, y - f, l.bayw + 5, 2 * f, f, INK, 170);
        if (!short_name) {
            shore_disc(p, x, y - 2, r, PAPER, 255);
            for (int j = 0; j <= r; j++)
                shore_box(p, x - r + j, y - 1 + j, 2 * (r - j) + 1, 1, 0, PAPER, 255);
            shore_box(p, x, y + r, 1, 2, 0, PAPER, 255);
            shore_disc(p, x, y - 2, smax(1, r / 2), 0x4e5274, 255);
        }
        int nx = short_name ? l.bayx + 2 : x + f;
        shore_label(p, nx, y, f, -1, PAPER, names[s->cfg.bay]);
        arrow(p, nx + shore_twidth(f, names[s->cfg.bay]) + f * 2 / 3, y, f / 2, PAPER, true);
    }
    char clock[8];
    if (s->invalid_time)
        snprintf(clock, sizeof clock, "--:--");
    else
        clock_text(clock, s->cfg.minute);
    int size = l.clock_size;
    int cy = l.round ? l.h * 24 / 100 : l.top + (l.sh - l.top) * 30 / 100;
    int cx = l.round ? l.w / 2 : l.margin - 2;
    if (s->cfg.panorama)
        cy = l.round ? l.h * 28 / 100 : l.top + (l.sh - l.top) * 22 / 100;
    if (l.top_bar)
        cy = s->cfg.panorama ? l.h / 2 : (l.top + 10 + l.sh) / 2;
    if (!l.round && l.min_target)
        cy = smax(cy, l.top + smax(l.min_target / 2, l.font) + size / 2 + 3);
    cy = smax(cy, l.top + (f + size) / 2 + 2);
    shore_label(p, cx + 1, cy + 1, size, l.round ? 0 : -1, 0x263558, clock);
    shore_label(p, cx, cy, size, l.round ? 0 : -1, 0xfff9ee, clock);
    if (!s->hidden) {
        transport(p, s);
        const shore_colors_t *theme = shore_skin_colors(&s->skin, s->cfg.theme);
        shore_box(p, 154, y - 21, 64, 42, 21, theme->panel, s->pressed == HIT_THEME ? 255 : 210);
        shore_label(p, 186, y, 18, 0, theme->text, "主题");
    }
    if (!s->following) {
        int top = return_top(s);
        shore_box(p, 24, top, 154, 46, 23, INK, s->pressed == HIT_NOW ? 250 : 205);
        shore_label(p, 56, top + 23, 18, 0, SUN, "模拟");
        shore_label(p, 127, top + 23, 18, 0, PAPER, "回到现在");
    }
}
static void readout(paint_t p, const shore_ui_t *s)
{
    layout_t l = s->l;
    const shore_colors_t *colors = shore_skin_colors(&s->skin, s->cfg.theme);
    if (s->pressed == HIT_STATS)
        shore_box(p, l.px, l.py, l.pw, l.stats, 0, colors->line, 35);
    int pw = l.pw, x = l.px + smax(10, pw / 20), y = l.py + l.stats * 55 / 100;
    int f = bound(smin(pw / 24, l.stats / 3), 12, 26), size = smin(pw / 11, l.stats * 7 / 10);
    if (l.compact) {
        f = 12;
        size = 24;
        y = l.py + l.stats / 3;
    }
    if (l.round) {
        f = bound(pw / 18, 12, 24);
        size = pw / 10;
        y = l.py + l.stats / 2;
    }
    if (l.tiny && !l.round) {
        y = l.py + l.stats / 2;
        size = smin(22, l.stats * 7 / 10);
    }
    int t = s->cfg.minute, b = s->cfg.bay, cm = shore_level_cm(t, b);
    int next = shore_extreme(t, b, 1);
    bool peak = (int)shore_extreme((t + 1439) % 1440, b, 1) == t;
    bool rising = shore_level_cm(next, b) > 161;
    char value[16], when[8];
    snprintf(value, sizeof value, "%d.%02d", cm / 100, cm % 100);
    clock_text(when, next);
    int number = shore_twidth(size, value), unit = shore_twidth(f, "m");
    int space = smax(6, f * 3 / 4), chip = f * 4;
    if (l.round || l.tiny)
        x = (pw - number - unit - chip - space - f / 4) / 2;
    shore_label(p, x, y, size, -1, colors->text, value);
    x += number + f / 4;
    shore_label(p, x, y + size / 5, f, -1, colors->secondary, "m");
    x += unit + space;
    uint32_t tone = rising ? colors->line : colors->falling;
    shore_box(p, x, y - f * 4 / 5, chip, f * 8 / 5, f, tone, 34);
    int ax = x + f * 3 / 4, d = rising ? 1 : -1, a = f / 3;
    shore_stroke(p, ax - a, y + a * d, ax + a, y - a * d, 2, tone, 255);
    shore_stroke(p, ax - a / 2, y - a * d, ax + a, y - a * d, 2, tone, 255);
    shore_stroke(p, ax + a, y + a * d / 2, ax + a, y - a * d, 2, tone, 255);
    const char *state = peak ? (cm > 161 ? "高潮" : "低潮") : (rising ? "涨潮" : "退潮");
    shore_label(p, x + f * 5 / 2, y, f, 0, tone, state);
    if (l.round || l.tiny)
        return;
    int edge = l.px + pw - smax(9, pw / 20);
    if (l.compact)
        y = l.py + l.stats * 4 / 5;
    int remaining = edge - (x + chip) - f;
    const char *brief = rising ? "高潮" : "低潮";
    const char *full = rising ? "下次高潮" : "下次低潮";
    int sz = bound(f + 2, 12, 26), ww = shore_twidth(sz, when);
    bool long_text = l.compact || remaining >= ww + 6 * f;
    int tx = edge - f - ww;
    if (!l.compact && remaining < ww + 4 * f) {
        shore_label(p, edge - f, y - f * 2 / 3, f, 1, colors->secondary, brief);
        shore_label(p, edge - f, y + f * 2 / 3, sz, 1, colors->text, when);
    } else {
        shore_label(p, l.compact ? l.px + 10 : tx - f / 2, y, f, l.compact ? -1 : 1,
                    colors->secondary, long_text ? full : brief);
        shore_label(p, tx, y, sz, -1, colors->text, when);
    }
    arrow(p, edge - f / 4, y, f / 2, colors->secondary, false);
}
static void explore(shore_ui_t *s)
{
    if (s->following) {
        s->following = s->invalid_time = false;
        lv_obj_send_event(s->root, LV_EVENT_VALUE_CHANGED, NULL);
    }
}

static void scrub(lv_event_t *e)
{
    shore_ui_t *s = lv_event_get_user_data(e);
    explore(s);
    s->cfg.playing = false;
    lv_timer_pause(s->timer);
    s->cfg.minute = (shore_timeline_cursor(s->chart) * 1439 + 500) / 1000;
    s->fraction = 0;
    sync_widgets(s, false);
}
/* Coordinates and hits use the same layout, including the split between
 * playback and speed. Empty margins are intentionally inert. */
static hit_t hit(const shore_ui_t *s, int x, int y)
{
    const layout_t *l = &s->l;
    if (x < 0 || x >= l->w || y < 0 || y >= l->h)
        return HIT_NONE;
    if (l->round) {
        int dx = x - l->w / 2, dy = y - l->h / 2;
        if (dx * dx + dy * dy > l->w * l->w / 4)
            return HIT_NONE;
    }
    if (!s->following && x >= 24 && x < 178 && y >= return_top(s) && y < return_top(s) + 46)
        return HIT_NOW;
    if (x >= 154 && x < 218 && abs(y - l->top) <= 21)
        return HIT_THEME;
    int rr = bound(smax(l->font, l->sh / 12), 14, 32);
    int slop = bound(l->sw / 36, 3, 10);
    if (l->min_target) {
        int side = l->min_target;
        int radius = smax(rr, side / 2);
        int bar_top = smax(0, l->ty - radius);
        int bar_bottom = smax(bar_top + side, l->ty + radius + 1);
        if (l->round && !l->top_bar) {
            bar_top = smin(bar_top, l->h - 38);
            bar_bottom = l->h;
        }
        int left = l->top_bar ? l->tx : l->tx - slop;
        if (y >= bar_top && y < bar_bottom && x >= left && x < l->tx + l->tw + slop)
            return x < l->divider ? HIT_PLAY : HIT_SPEED;
        int top = smax(0, l->top - radius);
        if (y >= top && y < smax(top + side, l->top + radius + 1) &&
            x >= l->bayx - slop && x < l->bayx + l->bayw + slop)
            return HIT_BAY;
    } else {
        if (abs(y - l->ty) <= rr && x >= l->tx - slop && x < l->tx + l->tw + slop)
            return x < l->divider ? HIT_PLAY : HIT_SPEED;
        if (abs(y - l->top) <= rr && x >= l->bayx - slop && x < l->bayx + l->bayw + slop)
            return HIT_BAY;
    }
    if (x < l->sw && y < l->sh) {
        if (!l->round && y < l->top + rr / 2)
            return HIT_NONE;
        return HIT_SCENE;
    }
    if (x >= l->px && y >= l->py && y < l->py + l->stats)
        return HIT_STATS;
    return HIT_NONE;
}
size_t shore_target_row(const shore_ui_t *s, int y, uint8_t *row, size_t capacity)
{
    if (!s || !row || s->tile || s->asleep || y < 0 || y >= s->l.h || s->l.w < 1 ||
        capacity < (size_t)s->l.w)
        return 0;
    if (s->editing)
        return shore_timewheel_target_row(s->wheel, y, row, capacity);
    static const uint8_t ids[] = {SHORE_TARGET_NONE, SHORE_TARGET_BAY, SHORE_TARGET_PLAY,
                                  SHORE_TARGET_SPEED, SHORE_TARGET_SCENE, SHORE_TARGET_STATS,
                                  SHORE_TARGET_WAKE, SHORE_TARGET_THEME, SHORE_TARGET_NOW};
    // The LVGL timeline child receives input before its parent.
    lv_obj_t *chart = shore_timeline_object(s->chart);
    lv_area_t a, b;
    lv_obj_get_coords(s->root, &a);
    lv_obj_get_coords(chart, &b);
    bool on_chart = !lv_obj_is_hidden(chart) && y + a.y1 >= b.y1 &&
                    y + a.y1 <= b.y2;
    for (int x = 0; x < s->l.w; ++x) {
        hit_t part = hit(s, x, y);
        if (s->hidden && part != HIT_NONE && part != HIT_NOW)
            part = HIT_WAKE;
        row[x] = on_chart && x + a.x1 >= b.x1 && x + a.x1 <= b.x2 ? SHORE_TARGET_TIDE
                                                                    : ids[part];
    }
    return (size_t)s->l.w;
}
void shore_cancel_touch(shore_ui_t *s)
{
    if (s->editing)
        shore_timewheel_cancel_touch(s->wheel);
    if (s->pressed != HIT_NONE) {
        s->pressed = HIT_NONE;
        lv_obj_invalidate(s->root);
    }
}
shore_timewheel_t *shore_time_editor(shore_ui_t *s)
{
    return s && s->editing ? s->wheel : NULL;
}
bool shore_finish_time(shore_ui_t *s, bool accept)
{
    if (!shore_time_editor(s))
        return false;
    shore_timewheel_config_t c;
    if (!shore_timewheel_read(s->wheel, &c))
        return false;
    shore_timewheel_cancel_touch(s->wheel);
    s->editing = false;
    lv_obj_set_hidden(shore_timewheel_object(s->wheel), true);
    s->last_tick = s->idle_since = lv_tick_get();
    if (accept) {
        explore(s);
        s->cfg.minute = c.minute;
        s->cfg.playing = false;
        s->fraction = 0;
        sync_widgets(s, false);
    } else if (s->cfg.playing && !s->asleep)
        lv_timer_resume(s->timer);
    lv_obj_invalidate(s->root);
    return true;
}
static void finish_editor(lv_event_t *ev)
{
    shore_finish_time(lv_event_get_user_data(ev), lv_event_get_code(ev) == LV_EVENT_READY);
}
bool shore_edit_time(shore_ui_t *s)
{
    if (!s || s->editing || s->tile || s->asleep || s->l.w < 128 || s->l.h < 128 ||
        (s->l.round && s->l.w != s->l.h))
        return false;
    shore_timewheel_config_t c = {s->cfg.shape, s->cfg.theme, s->cfg.minute, 1};
    if (!s->wheel) {
        s->wheel = shore_timewheel_create(s->root, &c);
        if (!s->wheel)
            return false;
        lv_obj_t *obj = shore_timewheel_object(s->wheel);
        if (!lv_obj_add_event_cb(obj, finish_editor, LV_EVENT_READY, s) ||
            !lv_obj_add_event_cb(obj, finish_editor, LV_EVENT_CANCEL, s)) {
            lv_obj_delete(obj);
            s->wheel = NULL;
            return false;
        }
    } else if (!shore_timewheel_configure(s->wheel, &c))
        return false;
    shore_palette_t p = shore_skin_copy(&s->skin);
    shore_timewheel_palette(s->wheel, s->skin.active ? &p : NULL);
    shore_cancel_touch(s);
    lv_timer_pause(s->timer);
    s->editing = true;
    s->hidden = false;
    lv_obj_set_hidden(shore_timewheel_object(s->wheel), false);
    lv_obj_invalidate(s->root);
    return true;
}
static void pointer(shore_ui_t *s, lv_event_code_t code, int x, int y)
{
    const layout_t *l = &s->l;
    if (code == LV_EVENT_PRESSED) {
        s->start_x = x;
        s->start_y = y;
        s->moved = false;
        s->idle_since = lv_tick_get();
        s->pressed = hit(s, x, y);
        if (s->hidden && s->pressed != HIT_NONE && s->pressed != HIT_NOW) {
            s->hidden = false;
            s->pressed = HIT_WAKE;
        }
        if (s->pressed != HIT_NONE && s->pressed != HIT_SCENE)
            lv_obj_invalidate(s->root);
        return;
    }
    hit_t start = s->pressed;
    if (start == HIT_NONE)
        return;
    s->idle_since = lv_tick_get();
    int dx = x - s->start_x, dy = y - s->start_y;
    int tolerance = bound(smin(l->sw, l->sh) / 14, 6, 20);
    if (abs(dx) > tolerance || abs(dy) > tolerance)
        s->moved = true;
    if (code == LV_EVENT_PRESSING) {
        if (start != HIT_SCENE && start != HIT_WAKE && (s->moved || start != hit(s, x, y)))
            shore_cancel_touch(s);
        return;
    }
    if (code == LV_EVENT_LONG_PRESSED) {
        if (!s->moved && start == HIT_SPEED && hit(s, x, y) == start) {
            shore_edit_time(s);
            return;
        }
        if (!s->moved && (start == HIT_WAKE || (start == HIT_SCENE && hit(s, x, y) == start))) {
            shore_cancel_touch(s);
            shore_action(s, SHORE_CHANGE_VIEW);
        }
        return;
    }
    shore_cancel_touch(s);
    if (start == HIT_SCENE && abs(dx) >= smax(24, l->sw / 6) && abs(dx) > abs(dy) * 2 &&
        hit(s, x, y) == HIT_SCENE) {
        shore_action(s, dx < 0 ? SHORE_NEXT : SHORE_PREV);
        return;
    }
    if (s->moved || start != hit(s, x, y))
        return;
    switch (start) {
    case HIT_NOW:
        lv_obj_send_event(s->root, LV_EVENT_READY, NULL);
        break;
    case HIT_THEME:
        shore_action(s, SHORE_CHANGE_THEME);
        break;
    case HIT_PLAY:
    case HIT_SCENE:
        shore_action(s, SHORE_TOGGLE);
        break;
    case HIT_BAY:
        shore_action(s, SHORE_BAY);
        break;
    case HIT_SPEED:
        shore_action(s, SHORE_FASTER);
        break;
    case HIT_STATS:
        shore_action(s, SHORE_NEXT);
        break;
    default:
        break;
    }
}
static void root_event(lv_event_t *e)
{
    shore_ui_t *s = lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_DELETE) {
        if (s->timer)
            lv_timer_delete(s->timer);
        free(s);
    } else if (code == LV_EVENT_SIZE_CHANGED)
        place(s);
    else if (s->tile || s->editing)
        return;
    else if (code == LV_EVENT_DRAW_POST) {
        paint_t p = shore_paint(e);
        hero(p, s);
        if (!s->cfg.panorama)
            readout(p, s);
    } else if (code == LV_EVENT_PRESS_LOST)
        shore_cancel_touch(s);
    else if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_RELEASED ||
             code == LV_EVENT_LONG_PRESSED) {
        lv_indev_t *dev = lv_event_get_indev(e);
        if (!dev || lv_indev_get_type(dev) != LV_INDEV_TYPE_POINTER)
            return;
        lv_point_t point;
        lv_indev_get_point(dev, &point);
        lv_area_t a;
        lv_obj_get_coords(s->root, &a);
        pointer(s, code, point.x - a.x1, point.y - a.y1);
    }
}
shore_ui_t *shore_create(lv_obj_t *parent, const shore_config_t *cfg)
{
    shore_ui_t *s = calloc(1, sizeof *s);
    if (!s)
        return NULL;
    s->root = shore_base(parent);
    if (!s->root) {
        free(s);
        return NULL;
    }
    lv_obj_set_style_bg_color(s->root, lv_color_hex(INK), 0);
    lv_obj_set_style_bg_opa(s->root, LV_OPA_COVER, 0);
    s->scene = shore_scene_create(s->root);
    s->chart = shore_timeline_create(s->root);
    if (!s->scene || !s->chart) {
        lv_obj_delete(s->root);
        free(s);
        return NULL;
    }
    if (!lv_obj_add_event_cb(s->root, root_event, LV_EVENT_ALL, s)) {
        lv_obj_delete(s->root);
        free(s);
        return NULL;
    }
    if (!lv_obj_add_event_cb(shore_timeline_object(s->chart), scrub, LV_EVENT_VALUE_CHANGED, s)) {
        lv_obj_delete(s->root);
        return NULL;
    }
    s->timer = lv_timer_create(update, 125, s);
    if (!s->timer) {
        lv_obj_delete(s->root);
        return NULL;
    }
    shore_config_t defaults = SHORE_DEFAULT;
    s->cfg.bay = 255;
    lv_obj_update_layout(s->root);
    shore_set(s, cfg ? *cfg : defaults);
    place(s);
    lv_obj_update_layout(s->root);
    if (!shore_texture_bytes(s)) {
        lv_obj_delete(s->root);
        return NULL;
    }
    return s;
}
lv_obj_t *shore_object(shore_ui_t *s)
{
    return s->root;
}
shore_config_t shore_get(const shore_ui_t *s)
{
    return s->cfg;
}
void shore_set(shore_ui_t *s, shore_config_t c)
{
    c.minute %= 1440;
    c.bay %= 3;
    c.speed = bound(c.speed, 1, 1800);
    if ((unsigned)c.theme > SHORE_OLED)
        c.theme = SHORE_DEEP;
    bool resize = c.shape != s->cfg.shape || c.panorama != s->cfg.panorama,
         series = c.bay != s->cfg.bay;
    if (c.theme != s->cfg.theme || s->cfg.bay == 255) {
        lv_obj_set_style_bg_color(s->root,
                                  lv_color_hex(shore_skin_colors(&s->skin, c.theme)->panel), 0);
        shore_timeline_theme(s->chart, c.theme);
    }
    // A producer may submit the current state every frame. An identical write
    // must not restart the clock, undo idle mode or dirty the entire display.
    const shore_config_t *old = &s->cfg;
    if (!resize && !series && old->minute == c.minute && old->speed == c.speed &&
        old->theme == c.theme && old->playing == c.playing && old->still == c.still)
        return;
    if (s->editing)
        shore_finish_time(s, false);
    s->hidden = false;
    s->idle_since = lv_tick_get();
    if (c.playing && !s->asleep)
        lv_timer_resume(s->timer);
    else
        lv_timer_pause(s->timer);
    if (c.minute != s->cfg.minute)
        s->fraction = 0;
    s->cfg = c;
    s->last_tick = lv_tick_get();
    if (resize)
        place(s);
    sync_widgets(s, series);
}
void shore_coast_embed(shore_ui_t *s, bool tile, bool asleep)
{
    if (s->asleep != asleep || s->tile != tile) {
        if (s->editing)
            shore_finish_time(s, false);
        s->last_tick = s->idle_since = lv_tick_get();
        s->hidden = false;
        s->asleep = asleep;
        if (asleep || !s->cfg.playing)
            lv_timer_pause(s->timer);
        else
            lv_timer_resume(s->timer);
    }
    if (s->tile != tile) {
        s->tile = tile;
        place(s);
        lv_obj_invalidate(s->root);
    }
}
bool shore_controls_visible(const shore_ui_t *s)
{
    return !s->hidden;
}
uint32_t shore_texture_bytes(const shore_ui_t *s)
{
    return shore_scene_bytes(s->scene);
}
void shore_set_partial(shore_ui_t *s, bool enabled)
{
    shore_scene_set_partial(s->scene, enabled);
}
bool shore_large_touch(const shore_ui_t *s)
{
    return s && s->large_touch;
}
bool shore_set_large_touch(shore_ui_t *s, bool enabled)
{
    if (!s)
        return false;
    if (s->large_touch == enabled)
        return true;
    if (s->editing || s->pressed != HIT_NONE || lv_obj_is_pressed(s->root) ||
        lv_obj_is_pressed(shore_timeline_object(s->chart)))
        return false;
    s->large_touch = enabled;
    place(s);
    lv_obj_update_layout(s->root);
    lv_obj_invalidate(s->root);
    return true;
}
bool shore_following(const shore_ui_t *s)
{
    return s->following;
}

void shore_follow_now(shore_ui_t *s, int minute)
{
    bool invalid = minute < 0;
    unsigned target = invalid ? 720 : (unsigned)minute % 1440;
    if (s->following && s->invalid_time == invalid && s->cfg.minute == target)
        return;
    if (!s->following) {
        s->hidden = false;
        s->idle_since = s->last_tick = lv_tick_get();
        s->cfg.speed = 1;
        s->cfg.playing = true;
        s->fraction = 0;
        if (!s->asleep && !s->editing)
            lv_timer_resume(s->timer);
    }
    s->following = true;
    s->invalid_time = invalid;
    s->cfg.minute = target;
    sync_widgets(s, false);
}

void shore_suspend(shore_ui_t *s, bool asleep)
{
    shore_cancel_touch(s);
    s->asleep = asleep;
    if (!asleep && s->hidden) {
        s->hidden = false;
        lv_obj_invalidate(s->root);
    }
    s->last_tick = s->idle_since = lv_tick_get();
    if (asleep || !s->cfg.playing || s->editing)
        lv_timer_pause(s->timer);
    else
        lv_timer_resume(s->timer);
}

void shore_action(shore_ui_t *s, shore_action_t a)
{
    bool appearance = a == SHORE_CHANGE_THEME || a == SHORE_CHANGE_VIEW || a == SHORE_BAY;
    if (!appearance)
        explore(s);
    shore_config_t c = s->cfg;
    switch (a) {
    case SHORE_CHANGE_VIEW:
        c.panorama = !c.panorama;
        break;
    case SHORE_CHANGE_THEME:
        c.theme = (shore_theme_t)((c.theme + 1) % 3);
        break;
    case SHORE_TOGGLE:
        c.playing = !c.playing;
        break;
    case SHORE_FASTER:
        c.speed = c.speed < 60 ? 60 : c.speed < 300 ? 300 : c.speed < 900 ? 900 : 1;
        break;
    case SHORE_BAY:
        c.bay = (c.bay + 1) % 3;
        break;
    case SHORE_NEXT:
    case SHORE_PREV:
        c.minute = shore_extreme(c.minute, c.bay, a == SHORE_NEXT ? 1 : -1);
        break;
    case SHORE_FORWARD_15:
        c.minute = (c.minute + 15) % 1440;
        break;
    case SHORE_BACK_15:
        c.minute = (c.minute + 1425) % 1440;
        break;
    }
    shore_set(s, c);
    if (appearance) {
        lv_obj_update_layout(s->root);
        lv_obj_send_event(s->root, LV_EVENT_VALUE_CHANGED, NULL);
    }
}

#ifdef SHORE_SIM_SNAPSHOT
uint32_t shore_sim_clock(const shore_ui_t *s, int field)
{
    if (field == 0)
        return s->phase;
    if (field == 1)
        return s->fraction;
    if (field == 2 && s->cfg.playing && s->cfg.panorama) {
        uint32_t elapsed = lv_tick_get() - s->idle_since;
        return elapsed < 3000 ? elapsed : 3000;
    }
    return 0;
}
bool shore_sim_restore(shore_ui_t *s, uint32_t phase, uint32_t fraction, unsigned idle,
                       unsigned hidden)
{
    if (!s || fraction >= 60000 || idle > 3000 || hidden > 1 ||
        ((idle || hidden) && !(s->cfg.panorama && s->cfg.playing)))
        return false;
    s->phase = phase;
    s->fraction = fraction;
    s->hidden = hidden != 0;
    s->last_tick = lv_tick_get();
    s->idle_since = s->last_tick - idle;
    sync_widgets(s, false);
    return true;
}
#endif

bool shore_ui_palette(shore_ui_t *s, const shore_palette_t *p)
{
    if (!s || !shore_skin_set(&s->skin, s->root, s->cfg.theme, p))
        return false;
    shore_timeline_palette(s->chart, p);
    if (s->editing)
        shore_timewheel_palette(s->wheel, p);
    return true;
}
#ifdef SHORE_SIM_SNAPSHOT
int shore_sim_speed_center(const shore_ui_t *s, int vertical)
{
    return vertical ? s->l.ty : (s->l.divider + s->l.tx + s->l.tw) / 2;
}
#endif
