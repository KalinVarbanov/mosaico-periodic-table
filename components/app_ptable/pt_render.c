// SPDX-License-Identifier: Apache-2.0
#include "pt_render.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---------- palette ---------- */

#define BG 0x05070Au
#define INK 0xEEF1F4u
#define MUTE 0x8A94A0u
#define FAINT 0x4A5560u
#define TRACK 0x151A20u
#define PANEL 0x0D1217u
#define PANEL_LINE 0x1B232Cu
#define NO_DATA 0x2A313Au
#define UNKNOWN 0x3A424Cu
#define PASTEL 0xC9CED6u
#define PASTEL_T 0.28f      /* confirmed with the user: one notch softer than full saturation */

static const uint32_t CAT_RAW[PT_CAT_COUNT] = {
    0xFF6B5B, 0xFFA64D, 0xF2CF4A, 0x8FD16A, 0x3FD1B4, 0x52B6FF, 0x8A92FF, 0xC77DFF, 0xFF8FC8, 0xD9A07A,
};
static const uint32_t RAMP[5] = {0x2C2A7A, 0x7A2F8F, 0xD1436B, 0xFF8A3D, 0xFFD84A};
static const char *const MODE_NAMES[PT_MODE_COUNT] = {
    "Category", "State at 20 \302\260C", "Block", "Electronegativity", "Density", "Melting point", "Discovery",
};

static uint32_t pastel(uint32_t c)
{
    return (c == NO_DATA || c == UNKNOWN) ? c : pt_mix(c, PASTEL, PASTEL_T);
}

static uint32_t text_on(uint32_t c)
{
    return pt_luma(c) > 0.55f ? 0x0A0C10u : 0xF4F6F8u;
}

static uint32_t ramp(float t)
{
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    const float f = t * 4.0f;
    int i = (int)f;
    if (i > 3) i = 3;
    return pt_mix(RAMP[i], RAMP[i + 1], f - (float)i);
}

uint32_t pt_category_color(int category)
{
    return pastel(CAT_RAW[(unsigned)category < PT_CAT_COUNT ? category : 0]);
}

const char *pt_mode_name(int mode)
{
    return (unsigned)mode < PT_MODE_COUNT ? MODE_NAMES[mode] : "";
}

static int era(const pt_element_t *e)
{
    return e->year == 0 ? 0 : e->year < 1800 ? 1 : e->year < 1900 ? 2 : e->year < 1950 ? 3 : 4;
}

static void legend(pt_palette_t *p, int n, const uint32_t *colors, const char *const *labels)
{
    p->legend_count = (uint8_t)n;
    for (int i = 0; i < n; ++i) {
        p->legend_color[i] = pastel(colors[i]);
        p->legend_label[i] = labels[i];
    }
}

void pt_palette_build(int mode, pt_palette_t *p)
{
    static const uint32_t STATE_C[4] = {0xF2CF4A, 0x52B6FF, 0xC77DFF, UNKNOWN};
    static const char *const STATE_L[4] = {"Solid", "Liquid", "Gas", "Unknown"};
    static const uint32_t BLOCK_C[4] = {0xFF6B5B, 0xF2CF4A, 0x52B6FF, 0x8FD16A};
    static const char *const BLOCK_L[4] = {"s-block", "p-block", "d-block", "f-block"};
    static const uint32_t ERA_C[5] = {0xFFD84A, 0xFF8A3D, 0xD1436B, 0x7A2F8F, 0x4A52C8};
    static const char *const ERA_L[5] = {"Ancient", "< 1800", "1800s", "1900\342\200\22349", "1950+"};
    memset(p, 0, sizeof(*p));
    int prop = -1;
    switch (mode) {
    case PT_MODE_STATE: legend(p, 4, STATE_C, STATE_L); break;
    case PT_MODE_BLOCK: legend(p, 4, BLOCK_C, BLOCK_L); break;
    case PT_MODE_DISCOVERY: legend(p, 5, ERA_C, ERA_L); break;
    case PT_MODE_EN: prop = PT_PROP_EN; p->heat_low = "low"; p->heat_high = "high"; break;
    case PT_MODE_DENSITY: prop = PT_PROP_DENSITY; p->heat_low = "light"; p->heat_high = "dense"; break;
    case PT_MODE_MELT: prop = PT_PROP_MELT; p->heat_low = "cold"; p->heat_high = "hot"; break;
    default:
        p->legend_count = PT_CAT_COUNT;
        for (int i = 0; i < PT_CAT_COUNT; ++i) {
            p->legend_color[i] = pt_category_color(i);
            p->legend_label[i] = pt_category_plural((pt_category_t)i);
        }
        break;
    }
    for (int i = 0; i < PT_ELEMENT_COUNT; ++i) {
        const pt_element_t *e = pt_element(i);
        int cls = -1;
        uint32_t c;
        switch (mode) {
        case PT_MODE_STATE: cls = e->state_expected ? 3 : e->state; c = p->legend_color[cls]; break;
        case PT_MODE_BLOCK: cls = e->block; c = p->legend_color[cls]; break;
        case PT_MODE_DISCOVERY: cls = era(e); c = p->legend_color[cls]; break;
        case PT_MODE_EN:
        case PT_MODE_DENSITY:
        case PT_MODE_MELT:
            c = e->rank[prop] < 0 ? NO_DATA : pastel(ramp((float)e->rank[prop] / 1000.0f));
            break;
        default: cls = e->category; c = p->legend_color[cls]; break;
        }
        p->color[i] = c;
        p->cls[i] = (int8_t)cls;
    }
}

/* ---------- table ---------- */

#define PX 26
#define PY 30
#define CW 25
#define CH 29
#define X0 6
#define Y0 64
#define FGAP 8
#define PREV_X (X0 + 2 * PX)
#define PREV_W (10 * PX - 1)
#define PREV_H (3 * PY - 1)
#define LEG_Y 362

static void cell_xy(const pt_element_t *e, int *x, int *y)
{
    *x = X0 + (e->col - 1) * PX;
    *y = Y0 + (e->row <= 7 ? (e->row - 1) * PY : 7 * PY + FGAP + (e->row - 9) * PY);
}

int pt_table_hit(int x, int y)
{
    for (int i = 0; i < PT_ELEMENT_COUNT; ++i) {
        int cx, cy;
        cell_xy(pt_element(i), &cx, &cy);
        if (x >= cx && x < cx + PX && y >= cy && y < cy + PY) {
            return i;
        }
    }
    return -1;
}

int pt_legend_layout(const pt_palette_t *p, pt_rect_t boxes[PT_LEGEND_MAX])
{
    const pt_font_t *f = pt_font(600, 11);
    const int n = p->legend_count, per_row = n > 5 ? 5 : n;
    if (!n) {
        return 0;
    }
    for (int r = 0; r * per_row < n; ++r) {
        const int first = r * per_row, last = first + per_row > n ? n : first + per_row;
        int total = 0, widths[PT_LEGEND_MAX];
        for (int k = first; k < last; ++k) {
            widths[k] = pt_text_width(f, p->legend_label[k]) + 21;
            total += widths[k];
        }
        int x = 240 - total / 2;
        for (int k = first; k < last; ++k) {
            boxes[k] = (pt_rect_t) {(int16_t)x, (int16_t)(LEG_Y + r * 30 - 14), (int16_t)widths[k], 28};
            x += widths[k];
        }
    }
    return n;
}

void pt_draw_table(pt_gfx_t *g, int mode, const pt_palette_t *p, int highlight, int last_viewed, bool hint)
{
    pt_fill(g, BG);
    /* mode pill */
    pt_rrect(g, PT_PILL_X, PT_PILL_Y, PT_PILL_W, PT_PILL_H, 17, 0x10151B, 255);
    pt_rrect_stroke(g, PT_PILL_X + 0.5f, PT_PILL_Y + 0.5f, PT_PILL_W - 1, PT_PILL_H - 1, 17, 1, 0x222B35, 255);
    const pt_font_t *arrow = pt_font(600, 16);
    pt_text(g, arrow, PT_PILL_X + 16, PT_PILL_Y + 16, "\342\200\271", MUTE, PT_ALIGN_CENTER);
    pt_text(g, arrow, PT_PILL_X + PT_PILL_W - 16, PT_PILL_Y + 16, "\342\200\272", MUTE, PT_ALIGN_CENTER);
    pt_text(g, pt_font(600, 14), 240, PT_PILL_Y + 17, pt_mode_name(mode), INK, PT_ALIGN_CENTER);

    /* f-block placeholders in group 3 */
    static const char *const PH[2][2] = {{"57", "71"}, {"89", "103"}};
    const pt_font_t *tiny = pt_font(600, 8);
    for (int k = 0; k < 2; ++k) {
        const float x = PREV_X, y = Y0 + (5 + k) * PY;
        const uint32_t c = mode == PT_MODE_CATEGORY ? pt_mix(pt_category_color(PT_CAT_LANTHANIDE + k), BG, 0.45f) : NO_DATA;
        pt_rrect_stroke(g, x + 0.5f, y + 0.5f, CW - 1, CH - 1, 4, 1, c, 200);
        pt_text(g, tiny, x + CW / 2.0f, y + 9, PH[k][0], MUTE, PT_ALIGN_CENTER);
        pt_text(g, tiny, x + CW / 2.0f, y + 20, PH[k][1], MUTE, PT_ALIGN_CENTER);
    }

    /* cells */
    const pt_font_t *sym = pt_font(700, 12);
    for (int i = 0; i < PT_ELEMENT_COUNT; ++i) {
        const pt_element_t *e = pt_element(i);
        int x, y;
        cell_xy(e, &x, &y);
        uint32_t col = p->color[i], ink = text_on(col);
        if (highlight >= 0 && p->cls[i] != highlight) {
            col = pt_mix(col, BG, 0.82f);
            ink = pt_mix(ink, BG, 0.7f);
        }
        pt_rrect(g, x, y, CW, CH, 4, col, 255);
        pt_text(g, sym, x + CW / 2.0f, y + CH / 2.0f, e->symbol, ink, PT_ALIGN_CENTER);
        if (i == last_viewed) {
            pt_rrect_stroke(g, x - 1, y - 1, CW + 2, CH + 2, 5, 1.5f, 0xFFFFFF, 255);
        }
    }

    if (hint) {
        pt_text(g, pt_font(500, 13), PREV_X + PREV_W / 2.0f, Y0 + 34, "Touch and slide to explore", MUTE, PT_ALIGN_CENTER);
        pt_text(g, pt_font(500, 12), PREV_X + PREV_W / 2.0f, Y0 + 54, "release to open", 0x5A6470, PT_ALIGN_CENTER);
    }

    /* legend */
    const pt_font_t *lf = pt_font(600, 11);
    if (p->legend_count) {
        pt_rect_t boxes[PT_LEGEND_MAX];
        const int n = pt_legend_layout(p, boxes);
        for (int k = 0; k < n; ++k) {
            const bool on = highlight == k, off = highlight >= 0 && !on;
            const float x = boxes[k].x, y = boxes[k].y + 14;
            if (on) {
                pt_rrect(g, x + 1, y - 12, boxes[k].w - 4, 24, 12, 0x1B2430, 255);
            }
            pt_circle(g, x + 9, y, 5, off ? pt_mix(p->legend_color[k], BG, 0.7f) : p->legend_color[k], 255);
            pt_text(g, lf, x + 18, y, p->legend_label[k], off ? 0x4A525C : 0xC9D0D8, PT_ALIGN_LEFT);
        }
    } else {
        uint32_t stops[9];
        for (int i = 0; i < 9; ++i) {
            stops[i] = pastel(ramp((float)i / 8.0f));
        }
        pt_hgradient(g, 120, LEG_Y - 5, 240, 10, stops, 9);
        pt_text(g, lf, 110, LEG_Y, p->heat_low, 0xC9D0D8, PT_ALIGN_RIGHT);
        pt_text(g, lf, 370, LEG_Y, p->heat_high, 0xC9D0D8, PT_ALIGN_LEFT);
        pt_text(g, lf, 240, LEG_Y + 24, "ranked \302\267 grey = no data", 0x5A6470, PT_ALIGN_CENTER);
    }
    pt_text(g, pt_font(600, 10), 240, 446, "118 ELEMENTS", 0x3C4550, PT_ALIGN_CENTER);
}

#define LOUPE_H 116
#define LOUPE_GAP 92 /* clear space between the finger point and the loupe edge */

/* Above the finger when it fits; near the top of the table it sits to the side
 * at the top of the screen, never below, where the hand would cover it. */
static void loupe_geom(int index, int fx, int fy, float *lx, float *ly, float *lw)
{
    const pt_element_t *e = pt_element(index);
    float w = (float)pt_text_width(pt_font(700, 16), e->name) + 32.0f;
    if (w < 128) w = 128;
    const float half_h = LOUPE_H / 2.0f;
    float x = (float)fx, y = (float)fy - LOUPE_GAP - half_h;
    if (y - half_h < 6) {
        y = 6 + half_h;
        x = fx < 240 ? (float)fx + 56 + w / 2 : (float)fx - 56 - w / 2;
    }
    /* keep clear of the R60 screen corners */
    if (x < w / 2 + 28) x = w / 2 + 28;
    if (x > 452 - w / 2) x = 452 - w / 2;
    *lx = x;
    *ly = y;
    *lw = w;
}

pt_rect_t pt_loupe_rect(int index, int fx, int fy)
{
    float lx, ly, lw;
    loupe_geom(index, fx, fy, &lx, &ly, &lw);
    int x0 = (int)(lx - lw / 2) - 10, y0 = (int)(ly - LOUPE_H / 2.0f) - 10;
    int x1 = (int)(lx + lw / 2) + 11, y1 = (int)(ly + LOUPE_H / 2.0f) + 11;
    int cx, cy;
    cell_xy(pt_element(index), &cx, &cy);
    if (cx - 3 < x0) x0 = cx - 3;
    if (cy - 3 < y0) y0 = cy - 3;
    if (cx + CW + 3 > x1) x1 = cx + CW + 3;
    if (cy + CH + 3 > y1) y1 = cy + CH + 3;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > PT_SCREEN) x1 = PT_SCREEN;
    if (y1 > PT_SCREEN) y1 = PT_SCREEN;
    return (pt_rect_t) {(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
}

void pt_draw_loupe(pt_gfx_t *g, const pt_palette_t *p, int index, int fx, int fy)
{
    const pt_element_t *e = pt_element(index);
    const uint32_t col = p->color[index], ink = text_on(col);
    int cx, cy;
    cell_xy(e, &cx, &cy);
    pt_rrect_stroke(g, cx - 1.5f, cy - 1.5f, CW + 3, CH + 3, 5, 2, 0xFFFFFF, 255);
    float lx, ly, lw;
    loupe_geom(index, fx, fy, &lx, &ly, &lw);
    const float x = lx - lw / 2, y = ly - LOUPE_H / 2.0f;
    for (int s = 3; s >= 1; --s) {      /* soft shadow from stacked translucent boxes */
        pt_rrect(g, x - 2 * s, y - 2 * s + 4, lw + 4 * s, LOUPE_H + 4 * s, 18 + 2 * s, 0x000000, 45);
    }
    pt_rrect(g, x, y, lw, LOUPE_H, 18, col, 255);
    pt_rrect_stroke(g, x, y, lw, LOUPE_H, 18, 3, 0xFFFFFF, 255);
    pt_text(g, pt_font(800, 54), lx, ly - 12, e->symbol, ink, PT_ALIGN_CENTER);
    pt_text(g, pt_font(700, 16), lx, ly + 36, e->name, ink, PT_ALIGN_CENTER);
}

/* ---------- detail pages ---------- */

#define BOHR_X 345
#define BOHR_Y 160
#define BOHR_R 90

static void upper(char *dst, size_t n, const char *src)
{
    size_t i = 0;
    for (; src[i] && i + 1 < n; ++i) {
        dst[i] = (src[i] >= 'a' && src[i] <= 'z') ? (char)(src[i] - 32) : src[i];
    }
    dst[i] = 0;
}

static void title(pt_gfx_t *g, const pt_element_t *e, const char *t)
{
    char name[40], line[48];
    upper(name, sizeof(name), e->name);
    snprintf(line, sizeof(line), "%u \302\267 %s", e->z, name);
    pt_text(g, pt_font(700, 13), 240, 74, line, pt_category_color(e->category), PT_ALIGN_CENTER);
    pt_text(g, pt_font(700, 24), 240, 99, t, INK, PT_ALIGN_CENTER);
}

static int atoi_simple(const char *s)
{
    int v = 0;
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s++ - '0');
    }
    return v;
}

static int codepoints(const char *s)
{
    int n = 0;
    for (; *s; ++s) {
        n += ((unsigned char)*s & 0xC0) != 0x80;
    }
    return n;
}

static void fact_box(pt_gfx_t *g, float x, float y, float w, float h, const char *label, const char *value,
                     int value_size)
{
    pt_rrect(g, x, y, w, h, 12, PANEL, 255);
    pt_rrect_stroke(g, x + 0.5f, y + 0.5f, w - 1, h - 1, 12, 1, PANEL_LINE, 255);
    pt_text(g, pt_font(700, 11), x + w / 2, y + 17, label, MUTE, PT_ALIGN_CENTER);
    /* shrink long values (discoverer names) until they fit */
    static const int SIZES[] = {20, 18, 17, 16, 15, 14, 13, 12, 11};
    const pt_font_t *f = pt_font(700, value_size);
    for (unsigned i = 0; i < sizeof(SIZES) / sizeof(SIZES[0]); ++i) {
        if (SIZES[i] > value_size) continue;
        f = pt_font(700, SIZES[i]);
        if (pt_text_width(f, value) <= w - 16) break;
    }
    pt_text(g, f, x + w / 2, y + h * 0.63f, value, INK, PT_ALIGN_CENTER);
}

static void page_overview(pt_gfx_t *g, const pt_element_t *e)
{
    const uint32_t col = pt_category_color(e->category), ink = text_on(col);
    pt_radial(g, 130, 150, 300, pt_mix(col, BG, 0.82f), BG);
    const float tx = 36, ty = 66, ts = 180;
    char buf[24];
    pt_rrect(g, tx, ty, ts, ts, 18, col, 255);
    snprintf(buf, sizeof(buf), "%u", e->z);
    pt_text(g, pt_font(700, 22), tx + 15, ty + 24, buf, ink, PT_ALIGN_LEFT);
    pt_text(g, pt_font(800, 84), tx + ts / 2, ty + ts / 2 + 2, e->symbol, ink, PT_ALIGN_CENTER);
    pt_text(g, pt_font(600, 17), tx + ts / 2, ty + ts - 22, e->mass, ink, PT_ALIGN_CENTER);

    /* Bohr model: nucleus and shells; electrons orbit in the overlay */
    pt_circle(g, BOHR_X, BOHR_Y, 13, col, 255);
    snprintf(buf, sizeof(buf), "%u", e->z);
    pt_text(g, pt_font(700, 10), BOHR_X, BOHR_Y, buf, ink, PT_ALIGN_CENTER);
    const int n = e->shell_count;
    for (int k = 0; k < n; ++k) {
        const float r = n == 1 ? 36.0f : 20.0f + (BOHR_R - 20.0f) / (float)(n - 1) * (float)k;
        pt_ring(g, BOHR_X, BOHR_Y, r, 1, 0x26303A, 255);
    }

    pt_text(g, pt_font(700, strlen(e->name) > 11 ? 36 : 44), 240, 288, e->name, INK, PT_ALIGN_CENTER);
    const char *cat = pt_category_name((pt_category_t)e->category);
    const pt_font_t *cf = pt_font(600, 16);
    const float cw = (float)pt_text_width(cf, cat) + 36;
    pt_rrect(g, 240 - cw / 2, 316, cw, 32, 16, pt_mix(col, BG, 0.8f), 255);
    pt_circle(g, 240 - cw / 2 + 16, 332, 5, col, 255);
    pt_text(g, cf, 240 + 7, 332, cat, col, PT_ALIGN_CENTER);

    static const char *const STATES[3] = {"Solid", "Liquid", "Gas"};
    char state[16], gp[24], year[16];
    snprintf(state, sizeof(state), "%s%s", STATES[e->state], e->state_expected ? "?" : "");
    if (e->row <= 7) {
        snprintf(gp, sizeof(gp), "%u \302\267 %u", e->group, e->period);
    } else {
        snprintf(gp, sizeof(gp), "3 (f) \302\267 %u", e->period);
    }
    if (e->year) {
        snprintf(year, sizeof(year), "%d", e->year);
    } else {
        snprintf(year, sizeof(year), "Ancient");
    }
    const char *labels[3] = {"STATE", "GROUP \302\267 PERIOD", "DISCOVERED"};
    const char *values[3] = {state, gp, year};
    for (int k = 0; k < 3; ++k) {
        fact_box(g, 30.0f + (float)k * 144.0f, 362, 132, 64, labels[k], values[k], 20);
    }
    pt_text(g, pt_font(600, 12), 240, 448, "\342\206\221  swipe up for more", FAINT, PT_ALIGN_CENTER);
}

static void page_properties(pt_gfx_t *g, const pt_element_t *e)
{
    static const char *const LABELS[PT_PROP_COUNT] = {
        "Atomic mass", "Density", "Melting point", "Boiling point",
        "Electronegativity", "Ionization energy", "Electron affinity", "Van der Waals radius",
    };
    const uint32_t col = pt_category_color(e->category);
    title(g, e, "Properties");
    const pt_font_t *lf = pt_font(500, 16), *kf = pt_font(500, 13), *vf = pt_font(700, 18);
    for (int k = 0; k < PT_PROP_COUNT; ++k) {
        const float y = 130.0f + (float)k * 40.0f, x0 = 34, x1 = 446;
        pt_text(g, lf, x0, y, LABELS[k], 0xAAB3BD, PT_ALIGN_LEFT);
        const char *kelvin = k == PT_PROP_MELT ? e->melt_k : k == PT_PROP_BOIL ? e->boil_k : "";
        if (*kelvin) {
            pt_text(g, kf, x0 + (float)pt_text_width(lf, LABELS[k]) + 10, y + 1, kelvin, 0x56606B, PT_ALIGN_LEFT);
        }
        const bool known = *e->value[k] != 0;
        const bool unknown_word = k == PT_PROP_DENSITY || k == PT_PROP_MELT || k == PT_PROP_BOIL;
        pt_text(g, vf, x1, y, known ? e->value[k] : unknown_word ? "unknown" : "\342\200\224",
                known ? INK : 0x56606B, PT_ALIGN_RIGHT);
        pt_rrect(g, x0, y + 15, x1 - x0, 4, 2, TRACK, 255);
        if (e->rank[k] >= 0) {
            float w = (x1 - x0) * (float)e->rank[k] / 1000.0f;
            pt_rrect(g, x0, y + 15, w < 4 ? 4 : w, 4, 2, col, 255);
        }
    }
    pt_text(g, pt_font(500, 12), 240, 454, "bars: rank among all known elements", FAINT, PT_ALIGN_CENTER);
}

static void page_electrons(pt_gfx_t *g, const pt_element_t *e)
{
    const uint32_t col = pt_category_color(e->category);
    title(g, e, "Electrons");
    pt_text(g, pt_font(700, codepoints(e->config) > 18 ? 26 : 32), 240, 146, e->config, INK, PT_ALIGN_CENTER);
    if (e->config_predicted) {
        pt_text(g, pt_font(500, 13), 240, 172, "predicted", 0x7A8590, PT_ALIGN_CENTER);
    }
    const pt_font_t *cap = pt_font(700, 12);
    pt_text(g, cap, 240, 194, "ELECTRONS PER SHELL", MUTE, PT_ALIGN_CENTER);
    const float shw = 54, sx = 240 - (float)e->shell_count * shw / 2;
    char buf[8];
    for (int k = 0; k < e->shell_count; ++k) {
        const float x = sx + (float)k * shw, y = 206;
        pt_rrect(g, x + 3, y, shw - 6, 50, 10, PANEL, 255);
        pt_rrect_stroke(g, x + 3.5f, y + 0.5f, shw - 7, 49, 10, 1, pt_mix(col, BG, 0.55f), 255);
        snprintf(buf, sizeof(buf), "%u", e->shells[k]);
        pt_text(g, pt_font(700, 22), x + shw / 2, y + 21, buf, INK, PT_ALIGN_CENTER);
        buf[0] = "KLMNOPQ"[k];
        buf[1] = 0;
        pt_text(g, pt_font(600, 11), x + shw / 2, y + 40, buf, 0x6A747E, PT_ALIGN_CENTER);
    }

    pt_text(g, cap, 240, 276, "OUTER ORBITALS", MUTE, PT_ALIGN_CENTER);
    float y = 290;
    const pt_font_t *of = pt_font(700, 16), *af = pt_font(700, 17);
    for (int k = 0; k < 2; ++k) {
        const char *s = e->outer[k];
        if (!s[0] || !s[1]) continue;
        const char l = s[1];
        const int count = atoi_simple(s + 2);
        const int boxes = l == 's' ? 1 : l == 'p' ? 3 : l == 'd' ? 5 : 7;
        const float bw = 32, x = 240 - boxes * bw / 2 + 20;
        char lbl[3] = {s[0], l, 0};
        pt_text(g, of, x - 12, y + 15, lbl, 0xAAB3BD, PT_ALIGN_RIGHT);
        for (int b = 0; b < boxes; ++b) {
            pt_rrect_stroke(g, x + (float)b * bw + 0.5f, y + 0.5f, bw - 4, 30, 5, 1, 0x3A4652, 255);
            const bool up = count > b, dn = count > boxes + b;
            if (up) {
                pt_text(g, af, x + (float)b * bw + (bw - 3) / 2, y + 15, dn ? "\342\206\221\342\206\223" : "\342\206\221",
                        col, PT_ALIGN_CENTER);
            }
        }
        y += 40;
    }

    pt_text(g, cap, 240, 382, "OXIDATION STATES", MUTE, PT_ALIGN_CENTER);
    char states[8][8];
    int n = 0;
    for (const char *p = e->oxidation; *p && n < 8;) {
        while (*p == ' ' || *p == ',') ++p;
        int len = 0;
        while (p[len] && p[len] != ',' && len < 7) ++len;
        if (!len) break;
        memcpy(states[n], p, (size_t)len);
        states[n][len] = 0;
        ++n;
        p += len;
    }
    const pt_font_t *sf = pt_font(700, 16);
    float total = -6, widths[8];
    for (int k = 0; k < n; ++k) {
        widths[k] = (float)pt_text_width(sf, states[k]) + 24;
        total += widths[k] + 6;
    }
    float x = 240 - total / 2;
    for (int k = 0; k < n; ++k) {
        pt_rrect(g, x, 396, widths[k], 32, 16, k == 0 ? pt_mix(col, BG, 0.75f) : 0x10161C, 255);
        pt_text(g, sf, x + widths[k] / 2, 412, states[k], k == 0 ? col : 0xC9D0D8, PT_ALIGN_CENTER);
        x += widths[k] + 6;
    }
    pt_text(g, pt_font(500, 12), 240, 448, "most common first", FAINT, PT_ALIGN_CENTER);
}

static void page_story(pt_gfx_t *g, const pt_element_t *e)
{
    const uint32_t col = pt_category_color(e->category);
    title(g, e, "Story");
    const float L = 34, W = 412;
    char year[16];
    if (e->year) {
        snprintf(year, sizeof(year), "%d", e->year);
    } else {
        snprintf(year, sizeof(year), "Ancient");
    }
    fact_box(g, L, 118, 140, 64, "DISCOVERED", year, 20);
    const char *by = e->discoverer[0] ? e->discoverer : e->year ? "Unknown" : "Known since antiquity";
    fact_box(g, L + 148, 118, 264, 64, "BY", by, 18);

    /* uses chips pinned near the bottom edge */
    pt_text(g, pt_font(700, 12), L + 4, 380, "USES", col, PT_ALIGN_LEFT);
    /* largest chip size that still shows every use */
    const pt_font_t *uf = pt_font(600, 17);
    for (int fs = 17; fs >= 13; --fs) {
        uf = pt_font(600, fs);
        float total = -8;
        for (const char *p = e->uses; *p;) {
            const char *bar = strchr(p, '|');
            const int len = bar ? (int)(bar - p) : (int)strlen(p);
            char chip[40];
            const int n = len < (int)sizeof(chip) - 1 ? len : (int)sizeof(chip) - 1;
            memcpy(chip, p, (size_t)n);
            chip[n] = 0;
            total += (float)pt_text_width(uf, chip) + 28 + 8;
            p += len;
            if (*p == '|') ++p;
        }
        if (total <= W) break;
    }
    float ux = L;
    for (const char *p = e->uses; *p;) {
        char chip[40];
        int len = 0;
        while (p[len] && p[len] != '|' && len < (int)sizeof(chip) - 1) ++len;
        memcpy(chip, p, (size_t)len);
        chip[len] = 0;
        p += len;
        if (*p == '|') ++p;
        const float w = (float)pt_text_width(uf, chip) + 28;
        if (ux + w > L + W + 4) break;
        pt_rrect(g, ux, 394, w, 38, 19, pt_mix(col, BG, 0.78f), 255);
        pt_text(g, uf, ux + w / 2, 413, chip, col, PT_ALIGN_CENTER);
        ux += w + 8;
    }

    /* name origin + story: largest size that ends above the uses row */
    for (int fs = 20; fs >= 14; --fs) {
        const float lh = roundf((float)fs * 1.4f);
        const pt_font_t *nf = pt_font(600, fs), *bf = pt_font(400, fs);
        const int n1 = pt_text_wrap(g, nf, L, 0, W, lh, e->name_origin, INK, false);
        const int n2 = pt_text_wrap(g, bf, L, 0, W, lh, e->story, INK, false);
        const float y_name = 210, y_body = y_name + 22 + (float)n1 * lh + 14;
        if (y_body + (float)n2 * lh <= 372 || fs == 14) {
            pt_text(g, pt_font(700, 12), L, y_name, "NAME ORIGIN", col, PT_ALIGN_LEFT);
            pt_text_wrap(g, nf, L, y_name + 22, W, lh, e->name_origin, INK, true);
            pt_rrect(g, L, y_body - 18, 28, 3, 1.5f, pt_mix(col, BG, 0.4f), 255);
            pt_text_wrap(g, bf, L, y_body, W, lh, e->story, 0xD4DAE0, true);
            break;
        }
    }
}

void pt_draw_page(pt_gfx_t *g, int index, int page)
{
    const pt_element_t *e = pt_element(index);
    pt_fill(g, BG);
    switch (page) {
    case 0: page_overview(g, e); break;
    case 1: page_properties(g, e); break;
    case 2: page_electrons(g, e); break;
    default: page_story(g, e); break;
    }
}

pt_rect_t pt_bohr_rect(void)
{
    return (pt_rect_t) {BOHR_X - BOHR_R - 4, BOHR_Y - BOHR_R - 4, 2 * BOHR_R + 8, 2 * BOHR_R + 8};
}

void pt_draw_electrons(pt_gfx_t *g, int index, float t_s, int ox, int oy)
{
    const pt_element_t *e = pt_element(index);
    const uint32_t col = pt_mix(pt_category_color(e->category), 0xFFFFFF, 0.35f);
    const int n = e->shell_count;
    for (int k = 0; k < n; ++k) {
        const float r = n == 1 ? 36.0f : 20.0f + (BOHR_R - 20.0f) / (float)(n - 1) * (float)k;
        const float speed = 0.6f / (float)(k + 1), a0 = t_s * speed * ((k & 1) ? -1.0f : 1.0f);
        const int c = e->shells[k];
        const float dot = c > 18 ? 1.8f : 2.6f, step = 6.2831853f / (float)c;
        for (int j = 0; j < c; ++j) {
            const float a = a0 + (float)j * step;
            pt_circle(g, (float)ox + BOHR_X + r * cosf(a), (float)oy + BOHR_Y + r * sinf(a), dot, col, 255);
        }
    }
}

void pt_draw_chrome(pt_gfx_t *g, int index, int page, int off_x, int off_y)
{
    (void)off_x;
    pt_rrect(g, 186, 14, 108, 38, 19, 0x0C1015, 220);
    pt_rrect_stroke(g, 186.5f, 14.5f, 107, 37, 19, 1, 0x222B35, 255);
    pt_text(g, pt_font(700, 14), 240, 33, "\342\200\271  TABLE", INK, PT_ALIGN_CENTER);
    for (int k = 0; k < PT_PAGE_COUNT; ++k) {
        pt_circle(g, 462, 210.0f + (float)k * 20.0f, k == page ? 4.0f : 3.0f, k == page ? INK : 0x36404A, 255);
    }
    if (page == 0 && off_y == 0) {
        char buf[16];
        const pt_font_t *f = pt_font(700, 14);
        if (index > 0) {
            snprintf(buf, sizeof(buf), "\342\200\271 %s", pt_element(index - 1)->symbol);
            pt_text(g, f, 12, 266, buf, FAINT, PT_ALIGN_LEFT);
        }
        if (index < PT_ELEMENT_COUNT - 1) {
            snprintf(buf, sizeof(buf), "%s \342\200\272", pt_element(index + 1)->symbol);
            pt_text(g, f, 446, 266, buf, FAINT, PT_ALIGN_RIGHT);
        }
    }
    if (page == 0 && off_y > 30) {
        const bool armed = off_y > 110;
        pt_text(g, pt_font(600, 12), 240, 66, armed ? "Release for table" : "Pull for table", armed ? INK : MUTE,
                PT_ALIGN_CENTER);
    }
}
