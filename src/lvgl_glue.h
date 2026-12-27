/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 ultramcu
 *
 * lvgl_glue.h — minimal, self-contained LVGL 8.3 glue for the Guition
 * JC4880P443 (ESP32-P4) BSP (guition-jc4880p4-bsp).
 */
#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool lvgl_glue_start(bool run_service_task);
bool lvgl_glue_lock(unsigned int timeout_ms);
void lvgl_glue_unlock(void);
unsigned int lvgl_glue_handler(void);

/** GT911 brought up successfully (may still be zero samples until first touch). */
bool lvgl_glue_touch_ok(void);
/** Count of pressed samples delivered to LVGL since boot. */
unsigned lvgl_glue_touch_samples(void);
/** Last native (nx,ny) and logical (lx,ly) sample; -1 if none. */
void lvgl_glue_touch_last(int *nx, int *ny, int *lx, int *ly);
/** Pure remap native portrait → logical landscape (host-testable). */
void lvgl_glue_map_touch(int px, int py, int *lx_out, int *ly_out);

#ifdef __cplusplus
}
#endif
