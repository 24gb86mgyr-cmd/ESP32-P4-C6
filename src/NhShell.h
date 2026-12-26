#pragma once
// Night Heron Home shell — Guition JC4880P443C (ESP32-P4+C6).
// Preserves wEXP-32 Terminal as a module. Wire from main: docs/NH-HOME-WIRE.md.

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

void nh_shell_install(lv_obj_t *screen,
                      lv_obj_t *title,
                      lv_obj_t *toggle,
                      lv_obj_t *out,
                      lv_obj_t *prompt,
                      lv_obj_t *in,
                      lv_obj_t *kb);

void nh_shell_show_home(void);
void nh_shell_open_terminal(void);
bool nh_shell_is_terminal(void);

#ifdef __cplusplus
}
#endif
