// SPDX-License-Identifier: Apache-2.0
/* Host render check: paints every screen into PPM files and times the bakes.
 *   gcc -O2 -Wall -I../include -I.. -I../../app_elements/include render_test.c ../pt_gfx.c ../pt_render.c
 *       ../pt_fonts_data.c ../../app_elements/pt_elements_data.c -lm -o render_test
 *   ./render_test <out_dir> [z ...] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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
        const unsigned char rgb[3] = {(unsigned char)((c >> 8) & 0xF8), (unsigned char)((c >> 3) & 0xFC),
                                      (unsigned char)((c << 3) & 0xF8)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static double now_ms(void)
{
    return (double)clock() * 1000.0 / CLOCKS_PER_SEC;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    pt_gfx_t g;
    pt_palette_t pal;
    char name[64];

    for (int m = 0; m < PT_MODE_COUNT; ++m) {
        pt_palette_build(m, &pal);
        pt_gfx_init(&g, frame, PT_SCREEN, 0, 0, PT_SCREEN, PT_SCREEN);
        const double t0 = now_ms();
        pt_draw_table(&g, m, &pal, -1, m == 0 ? 25 : -1, true);
        if (m == 0) {
            printf("table bake: %.2f ms\n", now_ms() - t0);
        }
        snprintf(name, sizeof(name), "table_mode%d", m);
        save(dir, name);
    }
    pt_palette_build(0, &pal);
    pt_gfx_init(&g, frame, PT_SCREEN, 0, 0, PT_SCREEN, PT_SCREEN);
    pt_draw_table(&g, 0, &pal, 2, -1, false);
    pt_draw_loupe(&g, &pal, 24, 200, 160);
    pt_ring(&g, 200, 160, 18, 2, 0xFF00FF, 255);
    save(dir, "table_loupe");
    pt_draw_table(&g, 0, &pal, -1, -1, false);
    pt_draw_loupe(&g, &pal, 1, 460, 75);
    pt_ring(&g, 460, 75, 18, 2, 0xFF00FF, 255); /* finger marker */
    save(dir, "table_loupe_top");
    pt_draw_table(&g, 0, &pal, -1, -1, false);
    pt_draw_loupe(&g, &pal, 103, 110, 258);
    pt_ring(&g, 110, 258, 18, 2, 0xFF00FF, 255);
    save(dir, "table_loupe_low");

    int zs[16] = {1, 26, 79, 92, 118}, nz = 5;
    if (argc > 2) {
        nz = 0;
        for (int i = 2; i < argc && nz < 16; ++i) zs[nz++] = atoi(argv[i]);
    }
    double worst = 0;
    for (int i = 0; i < nz; ++i) {
        for (int p = 0; p < PT_PAGE_COUNT; ++p) {
            pt_gfx_init(&g, frame, PT_SCREEN, 0, 0, PT_SCREEN, PT_SCREEN);
            const double t0 = now_ms();
            pt_draw_page(&g, zs[i] - 1, p);
            const double dt = now_ms() - t0;
            worst = dt > worst ? dt : worst;
            if (p == 0) pt_draw_electrons(&g, zs[i] - 1, 1.0f, 0, 0);
            pt_draw_chrome(&g, zs[i] - 1, p, 0, 0);
            snprintf(name, sizeof(name), "z%03d_p%d", zs[i], p);
            save(dir, name);
        }
    }
    /* every element and page must render without faults */
    for (int i = 0; i < PT_ELEMENT_COUNT; ++i)
        for (int p = 0; p < PT_PAGE_COUNT; ++p) {
            pt_gfx_init(&g, frame, PT_SCREEN, 0, 0, PT_SCREEN, PT_SCREEN);
            pt_draw_page(&g, i, p);
        }
    /* layout lint: the discoverer must fit the BY box at >= 14 px */
    for (int i = 0; i < PT_ELEMENT_COUNT; ++i) {
        const pt_element_t *e = pt_element(i);
        int fs = 18;
        while (fs > 11 && pt_text_width(pt_font(700, fs), e->discoverer) > 264 - 16) --fs;
        if (fs < 14) printf("LINT z=%d discoverer '%s' shrinks to %d px\n", e->z, e->discoverer, fs);
    }
    /* layout lint: all use chips fit the Story row at >= 15 px (mirrors page_story) */
    for (int i = 0; i < PT_ELEMENT_COUNT; ++i) {
        const pt_element_t *e = pt_element(i);
        int fs = 17;
        for (; fs >= 13; --fs) {
            float total = -8;
            for (const char *p = e->uses; *p;) {
                char chip[40];
                int len = 0;
                while (p[len] && p[len] != '|' && len < 39) ++len;
                memcpy(chip, p, (size_t)len);
                chip[len] = 0;
                p += len;
                if (*p == '|') ++p;
                total += (float)pt_text_width(pt_font(600, fs), chip) + 36;
            }
            if (total <= 412) break;
        }
        if (fs < 15) printf("LINT z=%d uses '%s' need %d px\n", e->z, e->uses, fs);
    }
    /* layout lint: name origin + story end above the uses row (mirrors page_story) */
    int hist[21] = {0};
    for (int i = 0; i < PT_ELEMENT_COUNT; ++i) {
        const pt_element_t *e = pt_element(i);
        int fs = 20;
        float end = 0;
        for (; fs >= 14; --fs) {
            const float lh = roundf((float)fs * 1.4f);
            const int n1 = pt_text_wrap(&g, pt_font(600, fs), 34, 0, 412, lh, e->name_origin, 0, false);
            const int n2 = pt_text_wrap(&g, pt_font(400, fs), 34, 0, 412, lh, e->story, 0, false);
            end = 210 + 22 + (float)n1 * lh + 14 + (float)n2 * lh;
            if (end <= 372) break;
        }
        if (fs < 14) {
            printf("LINT z=%d story overflows (ends at %.0f)\n", e->z, end);
        } else {
            ++hist[fs];
        }
    }
    printf("story sizes:");
    for (int fs = 14; fs <= 20; ++fs) printf(" %dpx=%d", fs, hist[fs]);
    printf("\n");
    printf("worst page bake on host: %.2f ms\n", worst);
    return 0;
}
