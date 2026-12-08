// SPDX-License-Identifier: Apache-2.0
#pragma once

/* Tiny anti-aliased RGB565 rasteriser (private to app_ptable). Pure C + libm.
 * A pt_gfx_t is a window onto a pixel buffer: all drawing takes screen
 * coordinates and is clipped to the window, so the same code bakes full-screen
 * layers and paints partial canvas regions. Colours are 0xRRGGBB. */

#include <stdbool.h>
#include <stdint.h>

#include "pt_fonts.h"

typedef struct {
    uint16_t *px;       /**< Pixel at screen (x0, y0). */
    int stride;         /**< In pixels. */
    int x0, y0;         /**< Screen position of px. */
    int cx0, cy0, cx1, cy1;   /**< Clip, screen coords, exclusive max. */
} pt_gfx_t;

typedef enum { PT_ALIGN_LEFT = 0, PT_ALIGN_CENTER, PT_ALIGN_RIGHT } pt_align_t;

void pt_gfx_init(pt_gfx_t *g, uint16_t *px, int stride, int x0, int y0, int w, int h);
/** Narrow the clip to the intersection with a rectangle. */
void pt_gfx_clip(pt_gfx_t *g, int x, int y, int w, int h);

static inline uint16_t pt_rgb565(uint32_t c)
{
    return (uint16_t)(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F));
}
uint32_t pt_mix(uint32_t a, uint32_t b, float t);    /**< a*(1-t) + b*t */
float pt_luma(uint32_t c);                            /**< 0..1 */

void pt_fill(pt_gfx_t *g, uint32_t color);
void pt_fill_rect(pt_gfx_t *g, int x, int y, int w, int h, uint32_t color);
/** Filled rounded rectangle, alpha 0..255. */
void pt_rrect(pt_gfx_t *g, float x, float y, float w, float h, float r, uint32_t color, int alpha);
void pt_rrect_stroke(pt_gfx_t *g, float x, float y, float w, float h, float r, float lw, uint32_t color, int alpha);
void pt_circle(pt_gfx_t *g, float cx, float cy, float r, uint32_t color, int alpha);
void pt_ring(pt_gfx_t *g, float cx, float cy, float r, float lw, uint32_t color, int alpha);
/** Horizontal gradient through n stops (evenly spaced) inside a rounded bar. */
void pt_hgradient(pt_gfx_t *g, float x, float y, float w, float h, const uint32_t *stops, int n);
/** Radial glow: colour at (cx,cy) fading to bg at radius r, over the clip. */
void pt_radial(pt_gfx_t *g, float cx, float cy, float r, uint32_t inner, uint32_t bg);

/** Font for weight 400..800 and pixel size: exact match, else nearest size. */
const pt_font_t *pt_font(int weight, int size);
/** Text width in px (UTF-8). */
int pt_text_width(const pt_font_t *f, const char *s);
/** Draw UTF-8 text; y is the vertical centre of capital letters. */
void pt_text(pt_gfx_t *g, const pt_font_t *f, float x, float y, const char *s, uint32_t color, pt_align_t align);
/** Word-wrap into width; returns the number of lines (draws only when draw). */
int pt_text_wrap(pt_gfx_t *g, const pt_font_t *f, float x, float y, float w, float line_h,
                 const char *s, uint32_t color, bool draw);
