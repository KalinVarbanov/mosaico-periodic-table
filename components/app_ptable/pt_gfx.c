// SPDX-License-Identifier: Apache-2.0
#include "pt_gfx.h"

#include <math.h>
#include <stddef.h>

#define CAP_CENTER 0.36f    /* Inter cap height / 2, in em: centres capitals on y */

void pt_gfx_init(pt_gfx_t *g, uint16_t *px, int stride, int x0, int y0, int w, int h)
{
    g->px = px;
    g->stride = stride;
    g->x0 = x0;
    g->y0 = y0;
    g->cx0 = x0;
    g->cy0 = y0;
    g->cx1 = x0 + w;
    g->cy1 = y0 + h;
}

void pt_gfx_clip(pt_gfx_t *g, int x, int y, int w, int h)
{
    if (x > g->cx0) g->cx0 = x;
    if (y > g->cy0) g->cy0 = y;
    if (x + w < g->cx1) g->cx1 = x + w;
    if (y + h < g->cy1) g->cy1 = y + h;
}

uint32_t pt_mix(uint32_t a, uint32_t b, float t)
{
    uint32_t out = 0;
    for (int s = 0; s <= 16; s += 8) {
        const float va = (float)((a >> s) & 255), vb = (float)((b >> s) & 255);
        int v = (int)(va + (vb - va) * t + 0.5f);
        v = v < 0 ? 0 : v > 255 ? 255 : v;
        out |= (uint32_t)v << s;
    }
    return out;
}

float pt_luma(uint32_t c)
{
    return (0.299f * (float)(c >> 16) + 0.587f * (float)((c >> 8) & 255) + 0.114f * (float)(c & 255)) / 255.0f;
}

static inline uint16_t *at(const pt_gfx_t *g, int x, int y)
{
    return g->px + (y - g->y0) * g->stride + (x - g->x0);
}

static inline uint32_t spread(uint16_t c)
{
    return ((uint32_t)c | ((uint32_t)c << 16)) & 0x07E0F81Fu;
}

/* 565 blend with a 0..255 coverage: 5-bit weights on the spread form. */
static inline void blend(uint16_t *d, uint32_t src_spread, unsigned a)
{
    if (a >= 252) {
        const uint32_t s = src_spread;
        *d = (uint16_t)((s & 0xFFFF) | (s >> 16));
        return;
    }
    const unsigned w = (a + 4) >> 3;
    if (!w) {
        return;
    }
    const uint32_t dst = spread(*d);
    const uint32_t r = ((dst * (32 - w) + src_spread * w) >> 5) & 0x07E0F81Fu;
    *d = (uint16_t)((r & 0xFFFF) | (r >> 16));
}

void pt_fill(pt_gfx_t *g, uint32_t color)
{
    pt_fill_rect(g, g->cx0, g->cy0, g->cx1 - g->cx0, g->cy1 - g->cy0, color);
}

void pt_fill_rect(pt_gfx_t *g, int x, int y, int w, int h, uint32_t color)
{
    int x1 = x + w, y1 = y + h;
    if (x < g->cx0) x = g->cx0;
    if (y < g->cy0) y = g->cy0;
    if (x1 > g->cx1) x1 = g->cx1;
    if (y1 > g->cy1) y1 = g->cy1;
    const uint16_t c = pt_rgb565(color);
    for (int yy = y; yy < y1; ++yy) {
        uint16_t *p = at(g, x, yy);
        for (int xx = x; xx < x1; ++xx) {
            *p++ = c;
        }
    }
}

/* Signed distance from a pixel centre to a rounded box (negative inside). */
static inline float rbox_sd(float px, float py, float cx, float cy, float hw, float hh, float r)
{
    const float qx = fabsf(px - cx) - (hw - r), qy = fabsf(py - cy) - (hh - r);
    if (qx <= 0.0f || qy <= 0.0f) {
        return (qx > qy ? qx : qy) - r;
    }
    return sqrtf(qx * qx + qy * qy) - r;
}

static void bounds(const pt_gfx_t *g, float x, float y, float w, float h, int *ix0, int *iy0, int *ix1, int *iy1)
{
    *ix0 = (int)floorf(x) - 1;
    *iy0 = (int)floorf(y) - 1;
    *ix1 = (int)ceilf(x + w) + 1;
    *iy1 = (int)ceilf(y + h) + 1;
    if (*ix0 < g->cx0) *ix0 = g->cx0;
    if (*iy0 < g->cy0) *iy0 = g->cy0;
    if (*ix1 > g->cx1) *ix1 = g->cx1;
    if (*iy1 > g->cy1) *iy1 = g->cy1;
}

void pt_rrect(pt_gfx_t *g, float x, float y, float w, float h, float r, uint32_t color, int alpha)
{
    int x0, y0, x1, y1;
    bounds(g, x, y, w, h, &x0, &y0, &x1, &y1);
    const float hw = w * 0.5f, hh = h * 0.5f, cx = x + hw, cy = y + hh;
    if (r > hw) r = hw;
    if (r > hh) r = hh;
    const uint32_t s = spread(pt_rgb565(color));
    for (int yy = y0; yy < y1; ++yy) {
        uint16_t *p = at(g, x0, yy);
        const float py = (float)yy + 0.5f;
        for (int xx = x0; xx < x1; ++xx, ++p) {
            const float d = rbox_sd((float)xx + 0.5f, py, cx, cy, hw, hh, r);
            if (d >= 0.5f) {
                continue;
            }
            const float cov = d <= -0.5f ? 1.0f : 0.5f - d;
            blend(p, s, (unsigned)(cov * (float)alpha));
        }
    }
}

void pt_rrect_stroke(pt_gfx_t *g, float x, float y, float w, float h, float r, float lw, uint32_t color, int alpha)
{
    int x0, y0, x1, y1;
    bounds(g, x - lw, y - lw, w + 2 * lw, h + 2 * lw, &x0, &y0, &x1, &y1);
    const float hw = w * 0.5f, hh = h * 0.5f, cx = x + hw, cy = y + hh, half = lw * 0.5f;
    if (r > hw) r = hw;
    if (r > hh) r = hh;
    const uint32_t s = spread(pt_rgb565(color));
    for (int yy = y0; yy < y1; ++yy) {
        uint16_t *p = at(g, x0, yy);
        const float py = (float)yy + 0.5f;
        for (int xx = x0; xx < x1; ++xx, ++p) {
            const float d = fabsf(rbox_sd((float)xx + 0.5f, py, cx, cy, hw, hh, r)) - half;
            if (d >= 0.5f) {
                continue;
            }
            const float cov = d <= -0.5f ? 1.0f : 0.5f - d;
            blend(p, s, (unsigned)(cov * (float)alpha));
        }
    }
}

void pt_circle(pt_gfx_t *g, float cx, float cy, float r, uint32_t color, int alpha)
{
    pt_rrect(g, cx - r, cy - r, 2 * r, 2 * r, r, color, alpha);
}

void pt_ring(pt_gfx_t *g, float cx, float cy, float r, float lw, uint32_t color, int alpha)
{
    int x0, y0, x1, y1;
    bounds(g, cx - r - lw, cy - r - lw, 2 * (r + lw), 2 * (r + lw), &x0, &y0, &x1, &y1);
    const uint32_t s = spread(pt_rgb565(color));
    const float half = lw * 0.5f, inner = r - half - 1.0f, outer = r + half + 1.0f;
    const float in2 = inner > 0 ? inner * inner : 0, out2 = outer * outer;
    for (int yy = y0; yy < y1; ++yy) {
        uint16_t *p = at(g, x0, yy);
        const float dy = (float)yy + 0.5f - cy;
        for (int xx = x0; xx < x1; ++xx, ++p) {
            const float dx = (float)xx + 0.5f - cx, d2 = dx * dx + dy * dy;
            if (d2 < in2 || d2 > out2) {
                continue;
            }
            const float d = fabsf(sqrtf(d2) - r) - half;
            if (d >= 0.5f) {
                continue;
            }
            const float cov = d <= -0.5f ? 1.0f : 0.5f - d;
            blend(p, s, (unsigned)(cov * (float)alpha));
        }
    }
}

void pt_hgradient(pt_gfx_t *g, float x, float y, float w, float h, const uint32_t *stops, int n)
{
    int x0, y0, x1, y1;
    bounds(g, x, y, w, h, &x0, &y0, &x1, &y1);
    const float hw = w * 0.5f, hh = h * 0.5f, cx = x + hw, cy = y + hh, r = hh;
    for (int xx = x0; xx < x1; ++xx) {
        float t = ((float)xx + 0.5f - x) / w;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        const float f = t * (float)(n - 1);
        int i = (int)f;
        if (i > n - 2) i = n - 2;
        const uint32_t s = spread(pt_rgb565(pt_mix(stops[i], stops[i + 1], f - (float)i)));
        for (int yy = y0; yy < y1; ++yy) {
            const float d = rbox_sd((float)xx + 0.5f, (float)yy + 0.5f, cx, cy, hw, hh, r);
            if (d >= 0.5f) {
                continue;
            }
            blend(at(g, xx, yy), s, (unsigned)((d <= -0.5f ? 1.0f : 0.5f - d) * 255.0f));
        }
    }
}

void pt_radial(pt_gfx_t *g, float cx, float cy, float r, uint32_t inner, uint32_t bg)
{
    /* 128-step palette plus a 2x2 ordered dither hides RGB565 banding in the soft glow. */
    enum { STEPS = 128 };
    uint16_t lut[STEPS + 2];
    for (int i = 0; i <= STEPS + 1; ++i) {
        lut[i] = pt_rgb565(pt_mix(inner, bg, i >= STEPS ? 1.0f : (float)i / (float)STEPS));
    }
    static const float DITHER[2][2] = {{0.0f, 0.5f}, {0.75f, 0.25f}};
    const float k = (float)STEPS / r;
    for (int yy = g->cy0; yy < g->cy1; ++yy) {
        uint16_t *p = at(g, g->cx0, yy);
        const float dy = (float)yy + 0.5f - cy;
        for (int xx = g->cx0; xx < g->cx1; ++xx) {
            const float dx = (float)xx + 0.5f - cx;
            int i = (int)(sqrtf(dx * dx + dy * dy) * k + DITHER[yy & 1][xx & 1]);
            *p++ = lut[i > STEPS ? STEPS : i];
        }
    }
}

/* ---------- text ---------- */

static inline int abs_i(int v)
{
    return v < 0 ? -v : v;
}

const pt_font_t *pt_font(int weight, int size)
{
    const pt_font_t *best = NULL;
    int best_cost = 1 << 30;
    for (unsigned i = 0; i < pt_font_table_count; ++i) {
        const pt_font_t *f = pt_font_table[i];
        int cost = abs_i(f->size - size) * 4 + abs_i(f->weight * 100 - weight) / 100;
        if (f->size > size) cost += 2;      /* prefer not to overflow the layout */
        if (cost < best_cost) {
            best_cost = cost;
            best = f;
        }
    }
    return best;
}

static uint32_t utf8_next(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t c = *p++;
    if (c >= 0xF0 && p[0] && p[1] && p[2]) {
        c = ((c & 7) << 18) | ((uint32_t)(p[0] & 63) << 12) | ((uint32_t)(p[1] & 63) << 6) | (p[2] & 63);
        p += 3;
    } else if (c >= 0xE0 && p[0] && p[1]) {
        c = ((c & 15) << 12) | ((uint32_t)(p[0] & 63) << 6) | (p[1] & 63);
        p += 2;
    } else if (c >= 0xC0 && p[0]) {
        c = ((c & 31) << 6) | (p[0] & 63);
        p += 1;
    }
    *s = (const char *)p;
    return c;
}

static const pt_glyph_t *glyph(const pt_font_t *f, uint32_t cp)
{
    int lo = 0, hi = (int)f->count - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        const uint32_t c = f->glyphs[mid].codepoint;
        if (c == cp) {
            return &f->glyphs[mid];
        }
        if (c < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return cp == '?' ? NULL : glyph(f, '?');
}

static int width_q4(const pt_font_t *f, const char *s, const char *end)
{
    int w = 0;
    while (*s && (!end || s < end)) {
        const pt_glyph_t *gl = glyph(f, utf8_next(&s));
        w += gl ? gl->advance_q4 : 0;
    }
    return w;
}

int pt_text_width(const pt_font_t *f, const char *s)
{
    return (width_q4(f, s, NULL) + 8) >> 4;
}

static void draw_run(pt_gfx_t *g, const pt_font_t *f, float x, float baseline, const char *s, const char *end,
                     uint32_t color)
{
    const uint32_t sp = spread(pt_rgb565(color));
    const int by = (int)floorf(baseline + 0.5f);
    float pen = x;
    while (*s && (!end || s < end)) {
        const pt_glyph_t *gl = glyph(f, utf8_next(&s));
        if (!gl) {
            continue;
        }
        const int gx = (int)floorf(pen + 0.5f) + gl->x_off, gy = by + gl->y_off;
        pen += (float)gl->advance_q4 / 16.0f;
        if (!gl->w || gx >= g->cx1 || gy >= g->cy1 || gx + gl->w <= g->cx0 || gy + gl->h <= g->cy0) {
            continue;
        }
        const uint8_t *src = f->bits + gl->offset;
        for (int yy = 0; yy < gl->h; ++yy) {
            const int sy = gy + yy;
            if (sy < g->cy0 || sy >= g->cy1) {
                continue;
            }
            int xa = 0, xb = gl->w;
            if (gx + xa < g->cx0) xa = g->cx0 - gx;
            if (gx + xb > g->cx1) xb = g->cx1 - gx;
            uint16_t *p = at(g, gx + xa, sy);
            const uint8_t *row = src + yy * gl->w;
            for (int xx = xa; xx < xb; ++xx, ++p) {
                if (row[xx]) {
                    blend(p, sp, row[xx]);
                }
            }
        }
    }
}

void pt_text(pt_gfx_t *g, const pt_font_t *f, float x, float y, const char *s, uint32_t color, pt_align_t align)
{
    if (!f || !s || !*s) {
        return;
    }
    if (align != PT_ALIGN_LEFT) {
        const float w = (float)width_q4(f, s, NULL) / 16.0f;
        x -= align == PT_ALIGN_CENTER ? w * 0.5f : w;
    }
    draw_run(g, f, x, y + CAP_CENTER * (float)f->size, s, NULL, color);
}

int pt_text_wrap(pt_gfx_t *g, const pt_font_t *f, float x, float y, float w, float line_h,
                 const char *s, uint32_t color, bool draw)
{
    if (!f || !s || !*s) {
        return 0;
    }
    const int max_q4 = (int)(w * 16.0f);
    int lines = 0;
    while (*s) {
        while (*s == ' ') ++s;
        if (!*s) break;
        const char *line_end = s, *p = s;
        /* Extend word by word while the line still fits. */
        while (*p) {
            const char *word_end = p;
            while (*word_end && *word_end != ' ') ++word_end;
            if (width_q4(f, s, word_end) > max_q4 && line_end != s) {
                break;
            }
            line_end = word_end;
            p = word_end;
            while (*p == ' ') ++p;
            if (line_end == s) break;   /* single over-long word */
        }
        if (draw) {
            draw_run(g, f, x, y + (float)lines * line_h + CAP_CENTER * (float)f->size, s, line_end, color);
        }
        ++lines;
        s = line_end;
    }
    return lines;
}
