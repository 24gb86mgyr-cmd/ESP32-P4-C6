#pragma once
/*
 * Night Heron Home shell — Guition JC4880P443C (ESP32-P4+C6)
 * JANUS owns this module. Do not edit src/nh_port/ here.
 * Contract: docs/NH-SHELL-CONTRACT.md
 */
#include <lvgl.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*nh_shell_layout_fn)(void);

/** Optional: ARGUS/main may register to handle module open (card index 0..5).
 *  Return true if handled. If unset, shell uses local instrument overlays /
 *  Terminal entry. */
typedef bool (*nh_shell_module_fn)(unsigned card_index);

void nh_shell_install(lv_obj_t *screen,
                      lv_obj_t *title,
                      lv_obj_t *toggle,
                      lv_obj_t *out,
                      lv_obj_t *prompt,
                      lv_obj_t *in,
                      lv_obj_t *kb,
                      nh_shell_layout_fn layout_cb);

/** Register module dispatcher (may be NULL). Call before or after install. */
void nh_shell_set_module_handler(nh_shell_module_fn fn);

void nh_shell_show_home(void);
void nh_shell_open_terminal(void);
bool nh_shell_is_terminal(void);

unsigned nh_shell_card_count(void);
const char *nh_shell_card_id(unsigned index);
bool nh_shell_card_live(unsigned index);

#ifdef __cplusplus
}
#endif
