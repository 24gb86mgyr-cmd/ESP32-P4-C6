#pragma once
// Night Heron Home shell seam for Guition JC4880P443C (ESP32-P4+C6).
// Contract: docs/NH-HOME-SHELL.md — implement in .cpp in a follow-up PR.
// Does not alter Terminal command dispatch until wired from main.

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Create Home grid and Terminal host container. Safe to call once after LVGL is up. */
void nh_shell_init(void);

/** Show Home; hide module surfaces. */
void nh_shell_show_home(void);

/** Show Terminal module surface (existing wEXP UI parent). */
void nh_shell_open_terminal(void);

/** True while Terminal module is the visible surface. */
bool nh_shell_is_terminal(void);

#ifdef __cplusplus
}
#endif
