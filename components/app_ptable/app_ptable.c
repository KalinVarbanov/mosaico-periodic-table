// SPDX-License-Identifier: Apache-2.0
#include "app_ptable.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pt_render.h"

/* Canvas APIs take the raw bind id (GSP_PTABLE_BIND_SCREEN). */
#define GSP_BUNDLE_ENABLE_RAW_IDS 1
#include "bundle_gsp.h"

/* ---------- tuning (values confirmed in the prototype) ---------- */

#define FRAME_MS 16             /* animation timer */
#define BOHR_FRAME_MS 33        /* orbiting electrons ~30 fps */
#define AXIS_SLOP_PX 10         /* movement before a drag picks an axis */
#define SWIPE_PX 80             /* commit distance */
#define FLICK_PX_PER_MS 0.5f    /* commit speed for short flicks */
#define FLICK_MIN_PX 30
#define PULL_BACK_PX 110        /* pull down on page 0 to return to the table */
#define PULL_MAX_PX 160
#define RUBBER 0.25f            /* resistance past the first/last element or page */
#define SLIDE_S 0.22f
#define PAGE_S 0.24f
#define SNAP_S 0.18f
#define SAVE_DELAY_MS 2000
#define BENCH_MS 2000
#define CACHE_SLOTS 6           /* current page + 4 neighbours + 1 spare */
#define BG565 0x0841u           /* = BG 0x05070A in RGB565 (close enough) */

typedef enum { SCREEN_TABLE = 0, SCREEN_DETAIL } screen_t;
typedef enum { TOUCH_NONE = 0, TOUCH_SCRUB, TOUCH_TAP, TOUCH_DETAIL } touch_t;
typedef enum { AXIS_NONE = 0, AXIS_X, AXIS_Y } axis_t;
typedef enum { DONE_NONE = 0, DONE_NEXT, DONE_PREV, DONE_PAGE_DOWN, DONE_PAGE_UP } done_t;

typedef struct {
    uint16_t *px;
    int16_t index;      /* -1 = empty */
    int8_t page;
    uint32_t stamp;
} slot_t;

struct app_ptable {
    esp_gsp_handle_t ui;
    app_ptable_hooks_t hooks;
    void *timer;
    bool benchmark;
    esp_gsp_err_t last_error;

    /* table */
    app_ptable_settings_t settings;
    pt_palette_t palette;
    uint16_t *table_layer;
    int highlight;              /* legend class, -1 = none */
    int focus;                  /* element under the finger while scrubbing, -1 = none */
    pt_rect_t loupe;            /* last painted loupe area (for dirty repaint) */
    bool loupe_shown;

    /* detail */
    screen_t screen;
    int cur, page;
    float off_x, off_y;
    slot_t slots[CACHE_SLOTS];
    uint32_t stamp;

    /* animation */
    bool anim;
    float *anim_prop, anim_from, anim_to, anim_k, anim_dur;
    done_t anim_done;
    uint32_t last_ms, bohr_ms;
    float t_s;

    /* touch */
    touch_t touch;
    axis_t axis;
    int32_t x0, y0, x, y;
    uint32_t t0;

    /* persistence + diagnostics */
    bool save_pending;
    uint32_t save_at;
    uint32_t gen, drawn_gen, frames, bench_at, bake_ms_max, bakes;
};

static void remember(struct app_ptable *s, esp_gsp_err_t err)
{
    if (err != ESP_GSP_OK) {
        s->last_error = err;
    }
}

static uint32_t now(const struct app_ptable *s)
{
    return s->hooks.now_ms(s->hooks.ctx);
}

static void repaint(struct app_ptable *s)
{
    ++s->gen;
    remember(s, esp_gsp_canvas_invalidate(s->ui, GSP_PTABLE_BIND_SCREEN));
}

static void repaint_rect(struct app_ptable *s, pt_rect_t r)
{
    if (r.w <= 0 || r.h <= 0) {
        return;
    }
    ++s->gen;
    const gsp_rect_t d = {r.x, r.y, r.x + r.w, r.y + r.h};
    remember(s, esp_gsp_canvas_invalidate_dirty(s->ui, GSP_PTABLE_BIND_SCREEN, d));
}

static pt_rect_t rect_union(pt_rect_t a, pt_rect_t b)
{
    if (a.w <= 0) return b;
    if (b.w <= 0) return a;
    const int x0 = a.x < b.x ? a.x : b.x, y0 = a.y < b.y ? a.y : b.y;
    const int x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
    const int y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
    return (pt_rect_t) {(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
}

static void settings_changed(struct app_ptable *s)
{
    s->save_pending = true;
    s->save_at = now(s) + SAVE_DELAY_MS;
}

/* ---------- layers ---------- */

static void bake_table(struct app_ptable *s)
{
    pt_gfx_t g;
    pt_gfx_init(&g, s->table_layer, PT_SCREEN, 0, 0, PT_SCREEN, PT_SCREEN);
    pt_draw_table(&g, s->settings.mode, &s->palette, s->highlight, s->settings.last_viewed, true);
}

static slot_t *find_slot(struct app_ptable *s, int index, int page)
{
    for (int i = 0; i < CACHE_SLOTS; ++i) {
        if (s->slots[i].index == index && s->slots[i].page == page) {
            return &s->slots[i];
        }
    }
    return NULL;
}

static bool wanted(const struct app_ptable *s, const slot_t *sl)
{
    if (sl->index < 0) return false;
    const int di = sl->index - s->cur, dp = sl->page - s->page;
    return (di == 0 && dp >= -1 && dp <= 1) || (dp == 0 && di >= -1 && di <= 1);
}

/* Return the baked page, baking into the least useful slot when missing. */
static slot_t *page_layer(struct app_ptable *s, int index, int page)
{
    if (index < 0 || index >= PT_ELEMENT_COUNT || page < 0 || page >= PT_PAGE_COUNT) {
        return NULL;
    }
    slot_t *sl = find_slot(s, index, page);
    if (!sl) {
        slot_t *victim = &s->slots[0];
        for (int i = 0; i < CACHE_SLOTS; ++i) {
            slot_t *c = &s->slots[i];
            if (c->index < 0) { victim = c; break; }
            const bool cw = wanted(s, c), vw = wanted(s, victim);
            if ((!cw && vw) || (cw == vw && c->stamp < victim->stamp)) victim = c;
        }
        const uint32_t t0 = s->benchmark ? now(s) : 0;
        pt_gfx_t g;
        pt_gfx_init(&g, victim->px, PT_SCREEN, 0, 0, PT_SCREEN, PT_SCREEN);
        pt_draw_page(&g, index, page);
        victim->index = (int16_t)index;
        victim->page = (int8_t)page;
        if (s->benchmark) {
            const uint32_t dt = now(s) - t0;
            if (dt > s->bake_ms_max) s->bake_ms_max = dt;
            ++s->bakes;
        }
        sl = victim;
    }
    sl->stamp = ++s->stamp;
    return sl;
}

/* Bake one missing neighbour per idle tick so swipes start instantly. */
static void prebake(struct app_ptable *s)
{
    const int want[4][2] = {{s->cur + 1, s->page}, {s->cur - 1, s->page}, {s->cur, s->page + 1}, {s->cur, s->page - 1}};
    for (int i = 0; i < 4; ++i) {
        const int idx = want[i][0], pg = want[i][1];
        if (idx >= 0 && idx < PT_ELEMENT_COUNT && pg >= 0 && pg < PT_PAGE_COUNT && !find_slot(s, idx, pg)) {
            (void)page_layer(s, idx, pg);
            return;
        }
    }
}

/* ---------- drawing (render task) ---------- */

static void fill_bg(uint16_t *dst, int n)
{
    for (int i = 0; i < n; ++i) dst[i] = BG565;
}

/* dst covers screen x0..x1; screen x shows row[x - dx] where that exists, else background. */
static void copy_span(uint16_t *dst, const uint16_t *row, int x0, int x1, int dx)
{
    int v0 = dx > x0 ? dx : x0, v1 = dx + PT_SCREEN < x1 ? dx + PT_SCREEN : x1;
    if (!row || v1 <= v0) {
        fill_bg(dst, x1 - x0);
        return;
    }
    fill_bg(dst, v0 - x0);
    memcpy(dst + (v0 - x0), row + (v0 - dx), (size_t)(v1 - v0) * 2);
    fill_bg(dst + (v1 - x0), x1 - v1);
}

/* Overlay only the part of row that lands inside x0..x1. */
static void overlay_span(uint16_t *dst, const uint16_t *row, int x0, int x1, int dx)
{
    const int v0 = dx > x0 ? dx : x0, v1 = dx + PT_SCREEN < x1 ? dx + PT_SCREEN : x1;
    if (row && v1 > v0) {
        memcpy(dst + (v0 - x0), row + (v0 - dx), (size_t)(v1 - v0) * 2);
    }
}

static void draw_screen(const esp_gsp_canvas_surface_t *surface, void *ctx)
{
    struct app_ptable *s = ctx;
    if (surface->pixel_format != ESP_GSP_CANVAS_PIXEL_RGB565) {
        return;
    }
    if (s->gen != s->drawn_gen) {
        s->drawn_gen = s->gen;
        ++s->frames;
    }
    const int rx = surface->x, ry = surface->y, rw = surface->width, rh = surface->height;
    const int stride = (int)(surface->stride_bytes / 2);
    uint16_t *out = surface->pixels;
    pt_gfx_t g;
    pt_gfx_init(&g, out, stride, rx, ry, rw, rh);

    if (s->screen == SCREEN_TABLE) {
        for (int y = 0; y < rh; ++y) {
            memcpy(out + y * stride, s->table_layer + (ry + y) * PT_SCREEN + rx, (size_t)rw * 2);
        }
        if (s->touch == TOUCH_SCRUB && s->focus >= 0) {
            pt_draw_loupe(&g, &s->palette, s->focus, s->x, s->y);
        }
        return;
    }

    const int ox = (int)lroundf(s->off_x), oy = (int)lroundf(s->off_y);
    const slot_t *a = find_slot(s, s->cur, s->page);
    const slot_t *b = NULL;
    int bdx = 0, bdy = 0, bidx = s->cur, bpage = s->page;
    if (ox != 0) {
        bidx = ox < 0 ? s->cur + 1 : s->cur - 1;
        bdx = ox < 0 ? ox + PT_SCREEN : ox - PT_SCREEN;
        b = find_slot(s, bidx, s->page);
    } else if (oy != 0) {
        bpage = oy < 0 ? s->page + 1 : s->page - 1;
        bdy = oy < 0 ? oy + PT_SCREEN : oy - PT_SCREEN;
        b = find_slot(s, s->cur, bpage);
    }
    for (int y = 0; y < rh; ++y) {
        const int sy = ry + y;
        uint16_t *dst = out + y * stride;
        if (ox != 0) {
            copy_span(dst, a ? a->px + sy * PT_SCREEN : NULL, rx, rx + rw, ox);
            overlay_span(dst, b ? b->px + sy * PT_SCREEN : NULL, rx, rx + rw, bdx);
        } else {
            const int ay = sy - oy, by = sy - bdy;
            const uint16_t *row = NULL;
            if (a && ay >= 0 && ay < PT_SCREEN) row = a->px + ay * PT_SCREEN;
            else if (b && by >= 0 && by < PT_SCREEN) row = b->px + by * PT_SCREEN;
            copy_span(dst, row, rx, rx + rw, 0);
        }
    }
    /* orbiting electrons on any visible overview page */
    if (s->page == 0) {
        pt_draw_electrons(&g, s->cur, s->t_s, ox, oy);
    }
    if (b && bpage == 0 && (bdx || bdy)) {
        pt_draw_electrons(&g, bidx, s->t_s, bdx, bdy);
    }
    pt_draw_chrome(&g, s->cur, s->page, ox, oy);
}

/* ---------- navigation ---------- */

static void animate(struct app_ptable *s, float *prop, float to, float dur, done_t done)
{
    s->anim = true;
    s->anim_prop = prop;
    s->anim_from = *prop;
    s->anim_to = to;
    s->anim_k = 0;
    s->anim_dur = dur;
    s->anim_done = done;
}

static void open_detail(struct app_ptable *s, int index, int page)
{
    s->cur = index;
    s->page = page;
    s->off_x = s->off_y = 0;
    s->anim = false;
    s->focus = -1;
    (void)page_layer(s, index, page);
    s->screen = SCREEN_DETAIL;
    if (s->hooks.tick) s->hooks.tick(s->hooks.ctx);
    repaint(s);
}

static void close_detail(struct app_ptable *s)
{
    s->settings.last_viewed = (int16_t)s->cur;
    settings_changed(s);
    s->screen = SCREEN_TABLE;
    s->off_x = s->off_y = 0;
    s->anim = false;
    s->focus = -1;
    bake_table(s);
    repaint(s);
}

static void set_mode(struct app_ptable *s, int mode)
{
    s->settings.mode = (uint8_t)((mode + PT_MODE_COUNT) % PT_MODE_COUNT);
    s->highlight = -1;
    pt_palette_build(s->settings.mode, &s->palette);
    settings_changed(s);
    bake_table(s);
    repaint(s);
}

static void finish_anim(struct app_ptable *s)
{
    switch (s->anim_done) {
    case DONE_NEXT: ++s->cur; break;
    case DONE_PREV: --s->cur; break;
    case DONE_PAGE_DOWN: ++s->page; break;
    case DONE_PAGE_UP: --s->page; break;
    default: break;
    }
    if (s->anim_done == DONE_NEXT || s->anim_done == DONE_PREV) {
        if (s->hooks.tick) s->hooks.tick(s->hooks.ctx);
    }
    s->off_x = s->off_y = 0;
    s->anim = false;
    (void)page_layer(s, s->cur, s->page);
}

/* ---------- touch ---------- */

static void table_tap(struct app_ptable *s, int x, int y)
{
    if (y >= PT_PILL_Y && y <= PT_PILL_Y + PT_PILL_H && x >= PT_PILL_X && x <= PT_PILL_X + PT_PILL_W) {
        set_mode(s, s->settings.mode + (x < PT_PILL_X + 44 ? -1 : 1));
        return;
    }
    pt_rect_t boxes[PT_LEGEND_MAX];
    const int n = pt_legend_layout(&s->palette, boxes);
    for (int k = 0; k < n; ++k) {
        if (x >= boxes[k].x && x < boxes[k].x + boxes[k].w && y >= boxes[k].y && y < boxes[k].y + boxes[k].h) {
            s->highlight = s->highlight == k ? -1 : k;
            bake_table(s);
            repaint(s);
            return;
        }
    }
}

static void detail_tap(struct app_ptable *s, int x, int y)
{
    if (y < PT_BACK_H && x > PT_BACK_X && x < PT_BACK_X + PT_BACK_W) {
        close_detail(s);
        return;
    }
    if (x > PT_DOTS_X && y > PT_DOTS_Y0 && y < PT_DOTS_Y1) {
        int p = (int)lroundf((float)(y - 210) / 20.0f);
        p = p < 0 ? 0 : p >= PT_PAGE_COUNT ? PT_PAGE_COUNT - 1 : p;
        if (p != s->page) {
            s->page = p;
            (void)page_layer(s, s->cur, p);
            repaint(s);
        }
    }
}

static void detail_move(struct app_ptable *s)
{
    const int dx = s->x - s->x0, dy = s->y - s->y0;
    if (s->axis == AXIS_NONE && dx * dx + dy * dy > AXIS_SLOP_PX * AXIS_SLOP_PX) {
        s->axis = abs(dx) > abs(dy) ? AXIS_X : AXIS_Y;
        /* make sure the neighbour this drag reveals is baked before the first frame */
        if (s->axis == AXIS_X) {
            (void)page_layer(s, s->cur + (dx < 0 ? 1 : -1), s->page);
        } else {
            (void)page_layer(s, s->cur, s->page + (dy < 0 ? 1 : -1));
        }
    }
    if (s->axis == AXIS_X) {
        const bool edge = (dx > 0 && s->cur == 0) || (dx < 0 && s->cur == PT_ELEMENT_COUNT - 1);
        if ((dx < 0) != (s->off_x < 0)) {
            (void)page_layer(s, s->cur + (dx < 0 ? 1 : -1), s->page);
        }
        s->off_x = edge ? (float)dx * RUBBER : (float)dx;
        repaint(s);
    } else if (s->axis == AXIS_Y) {
        if (dy < 0 && s->page == PT_PAGE_COUNT - 1) {
            s->off_y = (float)dy * RUBBER;
        } else if (dy > 0 && s->page == 0) {
            const float pull = (float)dy * 0.6f;
            s->off_y = pull > PULL_MAX_PX ? PULL_MAX_PX : pull;
        } else {
            if ((dy < 0) != (s->off_y < 0)) {
                (void)page_layer(s, s->cur, s->page + (dy < 0 ? 1 : -1));
            }
            s->off_y = (float)dy;
        }
        repaint(s);
    }
}

static void detail_release(struct app_ptable *s)
{
    const int dx = s->x - s->x0, dy = s->y - s->y0;
    const uint32_t dt_ms = now(s) - s->t0 + 1;
    if (s->axis == AXIS_NONE) {
        detail_tap(s, s->x, s->y);
        return;
    }
    if (s->axis == AXIS_X) {
        const bool fast = (float)abs(dx) / (float)dt_ms > FLICK_PX_PER_MS && abs(dx) > FLICK_MIN_PX;
        if ((dx < -SWIPE_PX || (fast && dx < 0)) && s->cur < PT_ELEMENT_COUNT - 1) {
            animate(s, &s->off_x, -PT_SCREEN, SLIDE_S, DONE_NEXT);
        } else if ((dx > SWIPE_PX || (fast && dx > 0)) && s->cur > 0) {
            animate(s, &s->off_x, PT_SCREEN, SLIDE_S, DONE_PREV);
        } else {
            animate(s, &s->off_x, 0, SNAP_S, DONE_NONE);
        }
        return;
    }
    const bool fast = (float)abs(dy) / (float)dt_ms > FLICK_PX_PER_MS && abs(dy) > FLICK_MIN_PX;
    if (s->page == 0 && s->off_y > PULL_BACK_PX) {
        close_detail(s);
    } else if ((dy < -SWIPE_PX || (fast && dy < 0)) && s->page < PT_PAGE_COUNT - 1) {
        animate(s, &s->off_y, -PT_SCREEN, PAGE_S, DONE_PAGE_DOWN);
    } else if ((dy > SWIPE_PX || (fast && dy > 0)) && s->page > 0) {
        animate(s, &s->off_y, PT_SCREEN, PAGE_S, DONE_PAGE_UP);
    } else {
        animate(s, &s->off_y, 0, SNAP_S, DONE_NONE);
    }
}

static void update_loupe(struct app_ptable *s)
{
    const pt_rect_t now_r = (s->touch == TOUCH_SCRUB && s->focus >= 0) ? pt_loupe_rect(s->focus, s->x, s->y)
                                                                      : (pt_rect_t) {0, 0, 0, 0};
    const pt_rect_t dirty = rect_union(s->loupe_shown ? s->loupe : (pt_rect_t) {0, 0, 0, 0}, now_r);
    s->loupe = now_r;
    s->loupe_shown = now_r.w > 0;
    repaint_rect(s, dirty);
}

static void on_pointer(esp_gsp_handle_t ui, int32_t x, int32_t y, bool pressed, void *ctx)
{
    struct app_ptable *s = ctx;
    (void)ui;
    if (pressed) {
        if (s->touch == TOUCH_NONE) {
            if (s->anim) {
                return;     /* let the running transition finish; matches the prototype */
            }
            s->x0 = s->x = x;
            s->y0 = s->y = y;
            s->t0 = now(s);
            s->axis = AXIS_NONE;
            if (s->screen == SCREEN_TABLE) {
                const int hit = pt_table_hit(x, y);
                s->touch = hit >= 0 ? TOUCH_SCRUB : TOUCH_TAP;
                s->focus = hit;
                if (hit >= 0) {
                    if (s->hooks.tick) s->hooks.tick(s->hooks.ctx);
                    update_loupe(s);
                }
            } else {
                s->touch = TOUCH_DETAIL;
            }
            return;
        }
        if (x == s->x && y == s->y) {
            return;
        }
        s->x = x;
        s->y = y;
        if (s->touch == TOUCH_SCRUB) {
            const int hit = pt_table_hit(x, y);
            if (hit != s->focus && hit >= 0 && s->hooks.tick) {
                s->hooks.tick(s->hooks.ctx);
            }
            s->focus = hit;
            update_loupe(s);
        } else if (s->touch == TOUCH_DETAIL) {
            detail_move(s);
        }
        return;
    }
    const touch_t kind = s->touch;
    s->touch = TOUCH_NONE;
    if (kind == TOUCH_SCRUB) {
        const int f = s->focus;
        update_loupe(s);
        if (f >= 0) {
            open_detail(s, f, 0);
        }
    } else if (kind == TOUCH_TAP) {
        table_tap(s, s->x, s->y);
    } else if (kind == TOUCH_DETAIL) {
        detail_release(s);
    }
}

/* ---------- timer ---------- */

static void frame_tick(esp_gsp_handle_t ui, void *ctx)
{
    struct app_ptable *s = ctx;
    (void)ui;
    const uint32_t t = now(s);
    float dt = (float)(t - s->last_ms) / 1000.0f;
    s->last_ms = t;
    if (dt > 0.1f) dt = 0.1f;
    s->t_s += dt;

    if (s->hooks.poll_back && s->hooks.poll_back(s->hooks.ctx)) {
        if (s->screen == SCREEN_DETAIL) {
            close_detail(s);
        } else if (s->highlight >= 0) {
            s->highlight = -1;
            bake_table(s);
            repaint(s);
        }
    }

    if (s->screen == SCREEN_DETAIL) {
        if (s->anim) {
            s->anim_k += dt / s->anim_dur;
            if (s->anim_k >= 1.0f) {
                finish_anim(s);
            } else {
                const float k = 1.0f - s->anim_k, e = 1.0f - k * k * k;
                *s->anim_prop = s->anim_from + (s->anim_to - s->anim_from) * e;
            }
            repaint(s);
        } else if (s->touch == TOUCH_NONE) {
            if (s->page == 0 && t - s->bohr_ms >= BOHR_FRAME_MS) {
                s->bohr_ms = t;
                repaint_rect(s, pt_bohr_rect());
            }
            prebake(s);
        }
    }

    if (s->save_pending && (int32_t)(t - s->save_at) >= 0) {
        s->save_pending = false;
        if (s->hooks.save_settings) s->hooks.save_settings(&s->settings, s->hooks.ctx);
    }
    if (s->benchmark && (int32_t)(t - s->bench_at) >= 0) {
        if (s->hooks.log) {
            char line[96];
            snprintf(line, sizeof(line), "fps=%.1f bakes=%u bake_max=%ums err=%d",
                     (double)s->frames * 1000.0 / BENCH_MS, (unsigned)s->bakes, (unsigned)s->bake_ms_max,
                     (int)s->last_error);
            s->hooks.log(line, s->hooks.ctx);
        }
        s->frames = s->bakes = s->bake_ms_max = 0;
        s->bench_at = t + BENCH_MS;
    }
}

/* ---------- lifecycle ---------- */

static void release(struct app_ptable *s)
{
    if (!s) return;
    free(s->table_layer);
    for (int i = 0; i < CACHE_SLOTS; ++i) free(s->slots[i].px);
    free(s);
}

esp_gsp_err_t app_ptable_create(esp_gsp_handle_t ui, const app_ptable_config_t *config, app_ptable_handle_t *out)
{
    if (!ui || !config || !out || !config->hooks.now_ms) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    *out = NULL;
    struct app_ptable *s = calloc(1, sizeof(*s));
    if (!s) return ESP_GSP_ERR_NO_MEM;
    s->ui = ui;
    s->hooks = config->hooks;
    s->benchmark = config->benchmark;
    s->settings = config->settings;
    if (s->settings.mode >= PT_MODE_COUNT) s->settings.mode = 0;
    if (s->settings.last_viewed < -1 || s->settings.last_viewed >= PT_ELEMENT_COUNT) s->settings.last_viewed = -1;
    s->highlight = s->focus = -1;
    const size_t layer = (size_t)PT_SCREEN * PT_SCREEN * sizeof(uint16_t);
    s->table_layer = malloc(layer);
    bool ok = s->table_layer != NULL;
    for (int i = 0; i < CACHE_SLOTS && ok; ++i) {
        s->slots[i].index = -1;
        s->slots[i].px = malloc(layer);
        ok = s->slots[i].px != NULL;
    }
    if (!ok) {
        release(s);
        return ESP_GSP_ERR_NO_MEM;
    }
    pt_palette_build(s->settings.mode, &s->palette);
    bake_table(s);
    s->last_ms = s->bench_at = now(s);
    if (config->open_element >= 0 && config->open_element < PT_ELEMENT_COUNT) {
        s->cur = config->open_element;
        s->page = config->open_page < PT_PAGE_COUNT ? config->open_page : 0;
        (void)page_layer(s, s->cur, s->page);
        s->screen = SCREEN_DETAIL;
    }
    /* Layers are complete before the canvas can call back. */
    esp_gsp_err_t err = esp_gsp_canvas_set_draw_cb(ui, GSP_PTABLE_BIND_SCREEN, draw_screen, s);
    if (err == ESP_GSP_OK) {
        s->timer = esp_gsp_timer_create(ui, FRAME_MS, frame_tick, s);
        err = s->timer ? ESP_GSP_OK : ESP_GSP_ERR_NO_MEM;
    }
    if (err == ESP_GSP_OK) {
        err = esp_gsp_set_pointer_observer(ui, on_pointer, s);
    }
    if (err != ESP_GSP_OK) {
        if (s->timer) (void)esp_gsp_timer_delete(ui, s->timer);
        (void)esp_gsp_canvas_stop(ui, GSP_PTABLE_BIND_SCREEN);
        (void)esp_gsp_flush(ui, 250);
        release(s);
        return err;
    }
    *out = s;
    return ESP_GSP_OK;
}

esp_gsp_err_t app_ptable_destroy(app_ptable_handle_t *handle)
{
    if (!handle || !*handle) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    struct app_ptable *s = *handle;
    (void)esp_gsp_set_pointer_observer(s->ui, NULL, NULL);
    if (s->timer) (void)esp_gsp_timer_delete(s->ui, s->timer);
    (void)esp_gsp_canvas_stop(s->ui, GSP_PTABLE_BIND_SCREEN);
    (void)esp_gsp_flush(s->ui, 250);
    release(s);
    *handle = NULL;
    return ESP_GSP_OK;
}
