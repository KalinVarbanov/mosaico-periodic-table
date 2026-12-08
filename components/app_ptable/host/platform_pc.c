// SPDX-License-Identifier: Apache-2.0
/* PC simulator adapter. Environment variables seed states for tests and store
 * images:
 *   PT_SIM_MODE=0..6       colour mode of the table
 *   PT_SIM_LAST=<z>        element outlined as last viewed (1..118)
 *   PT_SIM_ELEMENT=<z>     start on this element (1..118)
 *   PT_SIM_PAGE=0..3       page with PT_SIM_ELEMENT
 *   PT_SIM_BENCH=1         print frames/s and bake times to stderr */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

#include "app_ptable.h"
#include "gsp_sim_bridge.h"

static struct {
    app_ptable_handle_t controller;
} backend;

static uint32_t now_ms(void *ctx)
{
    (void)ctx;
#ifdef _WIN32
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (uint32_t)(c.QuadPart * 1000 / f.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
#endif
}

static void save(const app_ptable_settings_t *st, void *ctx)
{
    (void)ctx;
    fprintf(stderr, "ptable_backend: save mode=%u last=%d\n", st->mode, st->last_viewed);
}

static void log_line(const char *line, void *ctx)
{
    (void)ctx;
    fprintf(stderr, "ptable_backend: %s\n", line);
}

static int env_int(const char *name, int fallback)
{
    const char *v = getenv(name);
    return v && *v ? atoi(v) : fallback;
}

esp_gsp_err_t gsp_bridge_app_init(esp_gsp_handle_t ui)
{
    app_ptable_config_t config = {
        .settings = {.mode = (uint8_t)env_int("PT_SIM_MODE", 0), .last_viewed = (int16_t)(env_int("PT_SIM_LAST", 0) - 1)},
        .hooks = {.now_ms = now_ms, .save_settings = save, .log = log_line},
        .benchmark = env_int("PT_SIM_BENCH", 0) != 0,
        .open_element = (int16_t)(env_int("PT_SIM_ELEMENT", 0) - 1),
        .open_page = (uint8_t)env_int("PT_SIM_PAGE", 0),
    };
    return app_ptable_create(ui, &config, &backend.controller);
}

void gsp_bridge_app_deinit(esp_gsp_handle_t ui)
{
    (void)ui;
    if (backend.controller && app_ptable_destroy(&backend.controller) != ESP_GSP_OK) {
        fprintf(stderr, "ptable_backend: cleanup failed\n");
    }
}
