// SPDX-License-Identifier: Apache-2.0
#pragma once

/* Device side of the Periodic Table: AI (back) button, haptic ticks, clock,
 * settings in the app-owned NVS partition. Fills app_ptable hooks. */

#include "app_ptable.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Start the motor task and AI button, load stored settings (defaults when
 *  absent) and fill hooks. Missing motor/button only log a warning. */
esp_err_t app_device_start(app_ptable_settings_t *settings, app_ptable_hooks_t *hooks);

#ifdef __cplusplus
}
#endif
