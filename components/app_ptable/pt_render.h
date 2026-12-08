// SPDX-License-Identifier: Apache-2.0
#pragma once

/* Screen painter for the periodic table (private to app_ptable). Ported from
 * the confirmed prototype C:/WORKS/Mosaico/design/periodic-table-prototype.html.
 * Static content (table, detail pages) is baked into 480x480 layers; the loupe,
 * orbiting electrons and chrome are painted over the composed layers. */

#include <stdbool.h>
#include <stdint.h>

#include "pt_elements.h"
#include "pt_gfx.h"

#define PT_SCREEN 480
#define PT_PAGE_COUNT 4
#define PT_LEGEND_MAX 10

/* Hit areas (screen px). */
#define PT_PILL_X 140
#define PT_PILL_Y 16
#define PT_PILL_W 200
#define PT_PILL_H 34
#define PT_BACK_X 180   /* generous tap area around the 92x34 "TABLE" pill */
#define PT_BACK_W 120
#define PT_BACK_H 60
#define PT_DOTS_X 440   /* page dots column */
#define PT_DOTS_Y0 196
#define PT_DOTS_Y1 284

typedef enum {
    PT_MODE_CATEGORY = 0,
    PT_MODE_STATE,
    PT_MODE_BLOCK,
    PT_MODE_EN,
    PT_MODE_DENSITY,
    PT_MODE_MELT,
    PT_MODE_DISCOVERY,
    PT_MODE_COUNT
} pt_mode_t;

typedef struct {
    uint32_t color[PT_ELEMENT_COUNT];   /**< Cell colour per element. */
    int8_t cls[PT_ELEMENT_COUNT];       /**< Legend class, -1 for heat modes. */
    uint8_t legend_count;               /**< 0 for heat modes (gradient legend). */
    uint32_t legend_color[PT_LEGEND_MAX];
    const char *legend_label[PT_LEGEND_MAX];
    const char *heat_low, *heat_high;
} pt_palette_t;

typedef struct {
    int16_t x, y, w, h;
} pt_rect_t;

const char *pt_mode_name(int mode);
void pt_palette_build(int mode, pt_palette_t *p);
/** Category colour (pastel) used by the detail pages. */
uint32_t pt_category_color(int category);

/** Legend chip boxes for hit-testing; returns the count. */
int pt_legend_layout(const pt_palette_t *p, pt_rect_t boxes[PT_LEGEND_MAX]);
/** Element index under a screen point on the table, or -1. */
int pt_table_hit(int x, int y);

void pt_draw_table(pt_gfx_t *g, int mode, const pt_palette_t *p, int highlight, int last_viewed, bool hint);
/** Loupe (symbol + name) above the finger and the focus outline on the cell. */
void pt_draw_loupe(pt_gfx_t *g, const pt_palette_t *p, int index, int fx, int fy);
/** Screen rectangle covered by pt_draw_loupe (loupe, shadow and cell outline). */
pt_rect_t pt_loupe_rect(int index, int fx, int fy);

/** Bake one detail page of an element (everything static). */
void pt_draw_page(pt_gfx_t *g, int index, int page);
/** Orbiting electrons of the Bohr model on page 0, page origin at (ox, oy). */
void pt_draw_electrons(pt_gfx_t *g, int index, float t_s, int ox, int oy);
pt_rect_t pt_bohr_rect(void);
/** Fixed overlay of the detail screen: back pill, page dots, neighbours, pull hint. */
void pt_draw_chrome(pt_gfx_t *g, int index, int page, int off_x, int off_y);
