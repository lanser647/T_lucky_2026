// SPDX-License-Identifier: MIT
#include "internal.h"
#include <stdlib.h>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

#ifndef SHORE_ART_PIXELS
#define SHORE_ART_PIXELS 42000
#endif
#if SHORE_ART_PIXELS < 1
#error "SHORE_ART_PIXELS must be positive"
#endif
struct shore_scene {
    lv_obj_t *obj;
    lv_image_dsc_t image;
    int scale, minute, height, bay;
    size_t capacity;
    unsigned phase;
    bool round, whole;
    shore_motion_t motion;
};

static void invalidate_motion(shore_scene_t *s, const shore_motion_t *old, unsigned previous)
{
    lv_area_t obj;
    lv_obj_get_coords(s->obj, &obj);
    int k = s->scale;
    for (int i = 0; i < MOTION_COUNT; ++i) {
        if (i == GULLS && previous / 3 == s->phase / 3 && previous / 4 == s->phase / 4)
            continue;
        if (i == BOAT && previous / 3 == s->phase / 3 && previous / 5 == s->phase / 5)
            continue;
        lv_area_t a = old->box[i], b = s->motion.box[i];
        if (a.x1 > a.x2)
            a = b;
        else if (b.x1 <= b.x2) {
            a.x1 = smin(a.x1, b.x1);
            a.y1 = smin(a.y1, b.y1);
            a.x2 = smax(a.x2, b.x2);
            a.y2 = smax(a.y2, b.y2);
        }
        if (a.x1 > a.x2)
            continue;
        // A small boat's sail can cross the horizon. Its submerged end
        // is already in the water update and need not be submitted twice.
        if (i != WATER)
            a.y2 = smin(a.y2, s->motion.box[WATER].y1 - 1);
        // Convert inclusive texture bounds to absolute display pixels.
        // Keep a guard texel for LVGL's nearest-neighbour transform.
        int pad = k == 1 ? 0 : k;
        lv_area_t r = {smax(obj.x1, obj.x1 + a.x1 * k - pad), smax(obj.y1, obj.y1 + a.y1 * k - pad),
                       smin(obj.x2, obj.x1 + (a.x2 + 1) * k - 1 + pad),
                       smin(obj.y2, obj.y1 + (a.y2 + 1) * k - 1 + pad)};
#if LVGL_VERSION_MAJOR == 9 && LVGL_VERSION_MINOR == 4
        // LVGL 9.4 derives the scale step from the clipped width. Keep the
        // same horizontal sampling as a full render, but only send dirty rows.
        r.x1 = obj.x1;
        r.x2 = obj.x2;
#endif
        if (a.y1 <= a.y2 && r.x1 <= r.x2 && r.y1 <= r.y2)
            lv_obj_invalidate_area(s->obj, &r);
    }
}
static void redraw(shore_scene_t *s, bool animate, unsigned previous)
{
    lv_image_dsc_t *im = &s->image;
    if (im->data) {
        shore_motion_t old = s->motion;
        shore_art((uint16_t *)im->data, im->header.w, im->header.h, s->minute, s->height, s->bay,
                  s->phase, s->round, &s->motion);
        // Wind streaks and stars are distributed over the entire sky.
        // Update the whole scene whenever their shared phase changes.
        if (animate && !s->whole && previous / 6 == s->phase / 6) {
            invalidate_motion(s, &old, previous);
            return;
        }
    }
    lv_obj_invalidate(s->obj);
}
static void scene_event(lv_event_t *e)
{
    shore_scene_t *s = lv_event_get_user_data(e);
    lv_image_dsc_t *im = &s->image;
    switch (lv_event_get_code(e)) {
    case LV_EVENT_DELETE:
        free((void *)im->data);
        free(s);
        break;
    case LV_EVENT_SIZE_CHANGED: {
        int w = lv_obj_get_width(s->obj), h = lv_obj_get_height(s->obj);
        if (w < 1 || h < 1)
            return;
        int k = 1, sw = w, sh = h;
        while ((uint64_t)sw * sh > SHORE_ART_PIXELS) {
            ++k;
            sw = (w + k - 1) / k;
            sh = (h + k - 1) / k;
        }
        if (im->data && im->header.w == sw && im->header.h == sh && s->scale == k)
            break;
        // One allocation covers both 480px layouts, including the larger dashboard texture.
        size_t bytes = (size_t)sw * sh * 2;
        uint8_t *pixels = (uint8_t *)im->data;
        if (bytes > s->capacity) {
            size_t reserve = bytes < 62400 ? 62400 : bytes;
#ifdef ESP_PLATFORM
            uint8_t *next = heap_caps_malloc(reserve, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
            uint8_t *next = malloc(reserve);
#endif
            if (!next)
                return;
            free(pixels);
            pixels = next;
            s->capacity = reserve;
        }
        *im = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC,
                                          .cf = LV_COLOR_FORMAT_RGB565,
                                          .w = sw,
                                          .h = sh,
                                          .stride = sw * 2},
                               .data_size = (uint32_t)(sw * sh * 2),
                               .data = pixels};
        s->scale = k;
        redraw(s, false, 0);
        break;
    }
    case LV_EVENT_DRAW_MAIN: {
        paint_t p = shore_paint(e);
        if (!im->data) {
            shore_box(p, 0, 0, p.w, p.h, 0, 0x384e71, 255);
            break;
        }
        lv_draw_image_dsc_t d;
        lv_draw_image_dsc_init(&d);
        d.src = im;
        d.scale_x = d.scale_y = s->scale * 256;
        d.antialias = false;
        d.pivot.x = d.pivot.y = 0;
        lv_area_t a = {p.x, p.y, p.x + im->header.w - 1, p.y + im->header.h - 1};
        lv_draw_image(p.layer, &d, &a);
        break;
    }
    default:
        break;
    }
}
shore_scene_t *shore_scene_create(lv_obj_t *parent)
{
    shore_scene_t *s = calloc(1, sizeof *s);
    if (!s)
        return NULL;
    s->minute = 1062;
    s->obj = shore_base(parent);
    if (!s->obj) {
        free(s);
        return NULL;
    }
    lv_obj_set_clickable(s->obj, false);
    if (!lv_obj_add_event_cb(s->obj, scene_event, LV_EVENT_ALL, s)) {
        lv_obj_delete(s->obj);
        free(s);
        return NULL;
    }
    return s;
}
lv_obj_t *shore_scene_object(shore_scene_t *s)
{
    return s->obj;
}
uint32_t shore_scene_bytes(const shore_scene_t *s)
{
    return s->image.data ? s->image.data_size : 0;
}
void shore_scene_round(shore_scene_t *s, bool round)
{
    if (s->round != round) {
        s->round = round;
        redraw(s, false, 0);
    }
}
void shore_scene_set(shore_scene_t *s, unsigned minute, unsigned height, unsigned bay,
                     unsigned phase)
{
    int m = minute % 1440, b = bay % 3, h = height > 1000 ? 1000 : (int)height;
    bool animate = s->minute == m && s->height == h && s->bay == b;
    unsigned previous = s->phase;
    if (animate && previous == phase)
        return;
    s->minute = m;
    s->height = h;
    s->bay = b;
    s->phase = phase;
    redraw(s, animate, previous);
}
void shore_scene_set_partial(shore_scene_t *s, bool enabled)
{
    s->whole = !enabled;
}
