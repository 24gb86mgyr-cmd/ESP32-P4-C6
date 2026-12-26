#pragma once
// Night Heron Home shell — Guition JC4880P443C (ESP32-P4+C6).
// Preserves wEXP-32 Terminal as a module. See docs/NH-HOME-SHELL.md.

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Bind existing Terminal widgets and create Home. Call once after LVGL UI build. */
void nh_shell_install(lv_obj_t *screen,
                      lv_obj_t *title,
                      lv_obj_t *toggle,
                      lv_obj_t *out,
                      lv_obj_t *prompt,
                      lv_obj_t *in,
                      lv_obj_t *kb,
                      void (*restore_terminal_layout)(void));

void nh_shell_show_home(void);
void nh_shell_open_terminal(void);
bool nh_shell_is_terminal(void);

#ifdef __cplusplus
}
#endif
