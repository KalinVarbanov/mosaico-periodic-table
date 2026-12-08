// SPDX-License-Identifier: Apache-2.0
/* Renders the screens used by the store images with the app's own renderer.
 * Output: 480x480 PPM files in <out_dir>. See README.md. */
#include <stdio.h>
#include <stdlib.h>

#include "pt_render.h"

static uint16_t frame[PT_SCREEN * PT_SCREEN];

static void save(const char *dir, const char *name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        exit(1);
    }
    fprintf(f, "P6 %d %d 255\n", PT_SCREEN, PT_SCREEN);
    for (int i = 0; i < PT_SCREEN * PT_SCREEN; ++i) {
        const uint16_t c = frame[i];
        const unsigned char rgb[3] = {(unsigned char)(((c >> 11) & 31) * 255 / 31),
                                      (unsigned char)(((c >> 5) & 63) * 255 / 63), (unsigned char)((c & 31) * 255 / 31)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

/* Table in a colour mode, optionally with the loupe over element z (finger at its cell). */
static void table(const char *dir, const char *name, int mode, int loupe_z, int fx, int fy, bool hint)
{
    pt_gfx_t g;
    pt_palette_t pal;
    pt_palette_build(mode, &pal);
    pt_gfx_init(&g, frame, PT_SCREEN, 0, 0, PT_SCREEN, PT_SCREEN);
    pt_draw_table(&g, mode, &pal, -1, -1, hint);
    if (loupe_z > 0) {
        pt_draw_loupe(&g, &pal, loupe_z - 1, fx, fy);
    }
    save(dir, name);
}

/* Detail page as it appears on screen: baked page, orbiting electrons, chrome. */
static void page(const char *dir, int z, int p)
{
    pt_gfx_t g;
    char name[32];
    pt_gfx_init(&g, frame, PT_SCREEN, 0, 0, PT_SCREEN, PT_SCREEN);
    pt_draw_page(&g, z - 1, p);
    if (p == 0) {
        pt_draw_electrons(&g, z - 1, 2.4f, 0, 0);
    }
    pt_draw_chrome(&g, z - 1, p, 0, 0);
    snprintf(name, sizeof(name), "z%03d_p%d", z, p);
    save(dir, name);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    table(dir, "table", 0, 0, 0, 0, true);
    table(dir, "table_loupe_au", 0, 79, 278, 228, false);   /* gold, row 6: loupe above the finger */
    table(dir, "table_loupe_fe", 0, 26, 200, 168, false);   /* iron, row 4: loupe at the top, aside */
    for (int m = 1; m < PT_MODE_COUNT; ++m) {
        char name[32];
        snprintf(name, sizeof(name), "table_mode%d", m);
        table(dir, name, m, 0, 0, 0, false);
    }
    static const int ZS[] = {2, 6, 8, 26, 29, 47, 79, 80, 92, 94, 118};
    for (unsigned i = 0; i < sizeof(ZS) / sizeof(ZS[0]); ++i) {
        for (int p = 0; p < PT_PAGE_COUNT; ++p) {
            page(dir, ZS[i], p);
        }
    }
    return 0;
}
