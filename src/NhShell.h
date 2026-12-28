#pragma once
/*
 * Night Heron Home shell — Guition JC4880P443C (ESP32-P4+C6)
 *
 * JANUS owns this module. ARGUS owns src/main.cpp wiring only.
 * Contract: docs/NH-SHELL-CONTRACT.md
 *
 * Preserves wEXP-32 Terminal as module 0 (modes 1–26). Other cards are
 * PENDING until a later workstream activates them.
 */
#include <lvgl.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Optional: called after Home↔Terminal view change so main can restore KYBD layout. */
typedef void (*nh_shell_layout_fn)(void);

/**
 * Bind existing Terminal widgets and build the six-card Home carousel.
 * Call once after LVGL Terminal UI is created, under the LVGL lock/single-handler model.
 *
 * @param layout_cb  May be NULL. Invoked at end of show_home / open_terminal.
 */
void nh_shell_install(lv_obj_t *screen,
                      lv_obj_t *title,
                      lv_obj_t *toggle,
                      lv_obj_t *out,
                      lv_obj_t *prompt,
                      lv_obj_t *in,
                      lv_obj_t *kb,
                      nh_shell_layout_fn layout_cb);

/** Show Home carousel; hide Terminal chrome. */
void nh_shell_show_home(void);
void nh_shell_network_badge(const char *text);

/** Hide Home; show Terminal chrome (keyboard left to layout_cb / main). */
void nh_shell_open_terminal(void);

/** true when Terminal view is active. */
bool nh_shell_is_terminal(void);

/** Number of carousel cards (always 6 in this revision). */
unsigned nh_shell_card_count(void);

/** Stable id: "TERMINAL", "BLE", "WIFI", "RADIO", "NETWORK", "SYSTEM". */
const char *nh_shell_card_id(unsigned index);

/** true only for live modules (index 0 TERMINAL in this revision). */
bool nh_shell_card_live(unsigned index);

#ifdef __cplusplus
}
#endif
