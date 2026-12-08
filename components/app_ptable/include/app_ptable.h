// SPDX-License-Identifier: Apache-2.0
#pragma once

/* Periodic Table UI controller: portable (no IDF/FreeRTOS/BSP). It owns one
 * full-screen GSP canvas and draws everything itself. Contracts: ../README.md. */

#include <stdbool.h>
#include <stdint.h>

#include "esp_gsp.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct app_ptable *app_ptable_handle_t;

/** Persistent user state (stored by the platform). */
typedef struct {
    uint8_t mode;           /**< Colour mode 0..6 (Category, State, Block, EN, Density, Melt, Discovery). */
    int16_t last_viewed;    /**< Element index 0..117 outlined on the table, or -1. */
} app_ptable_settings_t;

/** Platform hooks; all run on the GSP render task and must return quickly. */
typedef struct {
    /** Milliseconds since an arbitrary epoch (animation clock). Required. */
    uint32_t (*now_ms)(void *ctx);
    /** Return true once per press of the hardware back (AI) button. Optional. */
    bool (*poll_back)(void *ctx);
    /** Store settings; called ~2 s after the last change. Optional. */
    void (*save_settings)(const app_ptable_settings_t *settings, void *ctx);
    /** Short haptic tick when the element changes. Optional. */
    void (*tick)(void *ctx);
    /** Diagnostics line (benchmark only). Optional. */
    void (*log)(const char *line, void *ctx);
    void *ctx;
} app_ptable_hooks_t;

typedef struct {
    app_ptable_settings_t settings;
    app_ptable_hooks_t hooks;
    bool benchmark;         /**< Log frames/s and bake times every 2 s through hooks.log. */
    int16_t open_element;   /**< Start on this element's page (store shots, tests); -1 = table. */
    uint8_t open_page;      /**< 0..3 with open_element. */
} app_ptable_config_t;

/** Create the controller on ui (scene with the "screen" canvas bind). */
esp_gsp_err_t app_ptable_create(esp_gsp_handle_t ui, const app_ptable_config_t *config, app_ptable_handle_t *out);

/** Detach callbacks and free; quiesce GSP first. */
esp_gsp_err_t app_ptable_destroy(app_ptable_handle_t *handle);

#ifdef __cplusplus
}
#endif
