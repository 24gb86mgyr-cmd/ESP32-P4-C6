// Night Heron Home shell for Guition P4 — keeps R01.6.x Terminal intact.
// Carousel of modules; only TERMINAL is live (wEXP-32 modes 1–26).
#include "NhShell.h"

#include <Arduino.h>

namespace {

lv_obj_t *home_root = nullptr;
lv_obj_t *home_btn = nullptr;
lv_obj_t *term_title = nullptr;
lv_obj_t *term_toggle = nullptr;
lv_obj_t *term_out = nullptr;
lv_obj_t *term_prompt = nullptr;
lv_obj_t *term_in = nullptr;
lv_obj_t *term_kb = nullptr;
bool terminal_visible = false;

void style_card(lv_obj_t *o) {
  lv_obj_set_style_bg_color(o, lv_color_hex(0x020906), 0);
  lv_obj_set_style_text_color(o, lv_color_hex(0x36ff98), 0);
  lv_obj_set_style_border_color(o, lv_color_hex(0x31885b), 0);
  lv_obj_set_style_border_width(o, 2, 0);
  lv_obj_set_style_text_font(o, &lv_font_unscii_16, 0);
  lv_obj_set_style_radius(o, 6, 0);
  lv_obj_set_style_bg_color(o, lv_color_hex(0x103322), LV_STATE_PRESSED);
}

void set_term_hidden(bool hidden) {
  auto flag = [](lv_obj_t *o, bool h) {
    if (!o) return;
    if (h) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
  };
  flag(term_title, hidden);
  flag(term_toggle, hidden);
  flag(term_out, hidden);
  flag(term_prompt, hidden);
  flag(term_in, hidden);
  flag(term_kb, hidden);
  flag(home_btn, hidden);
}

void on_open_terminal(lv_event_t *e) {
  LV_UNUSED(e);
  nh_shell_open_terminal();
}

void on_home(lv_event_t *e) {
  LV_UNUSED(e);
  nh_shell_show_home();
}

lv_obj_t *make_card(lv_obj_t *parent, const char *title, const char *detail, bool live,
                    lv_event_cb_t cb) {
  lv_obj_t *btn = lv_btn_create(parent);
  style_card(btn);
  lv_obj_set_size(btn, 230, 110);
  if (cb) lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
  else lv_obj_add_state(btn, LV_STATE_DISABLED);

  lv_obj_t *t = lv_label_create(btn);
  lv_label_set_text(t, title);
  lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 12);

  lv_obj_t *d = lv_label_create(btn);
  lv_label_set_text(d, detail);
  lv_obj_align(d, LV_ALIGN_CENTER, 0, 8);

  lv_obj_t *st = lv_label_create(btn);
  lv_label_set_text(st, live ? "LOCAL / READY" : "PENDING");
  lv_obj_align(st, LV_ALIGN_BOTTOM_MID, 0, -10);
  return btn;
}

}  // namespace

extern "C" void nh_shell_show_home(void) {
  if (!home_root) return;
  set_term_hidden(true);
  lv_obj_clear_flag(home_root, LV_OBJ_FLAG_HIDDEN);
  terminal_visible = false;
}

extern "C" void nh_shell_open_terminal(void) {
  if (!home_root) return;
  lv_obj_add_flag(home_root, LV_OBJ_FLAG_HIDDEN);
  set_term_hidden(false);
  if (term_kb) lv_obj_add_flag(term_kb, LV_OBJ_FLAG_HIDDEN);
  terminal_visible = true;
}

extern "C" bool nh_shell_is_terminal(void) { return terminal_visible; }

extern "C" void nh_shell_install(lv_obj_t *screen, lv_obj_t *title, lv_obj_t *toggle,
                                 lv_obj_t *out, lv_obj_t *prompt, lv_obj_t *in,
                                 lv_obj_t *kb) {
  term_title = title;
  term_toggle = toggle;
  term_out = out;
  term_prompt = prompt;
  term_in = in;
  term_kb = kb;

  home_btn = lv_btn_create(screen);
  style_card(home_btn);
  lv_obj_set_size(home_btn, 100, 30);
  lv_obj_set_pos(home_btn, 560, 2);
  lv_obj_t *hl = lv_label_create(home_btn);
  lv_label_set_text(hl, "HOME");
  lv_obj_center(hl);
  lv_obj_add_event_cb(home_btn, on_home, LV_EVENT_CLICKED, nullptr);

  home_root = lv_obj_create(screen);
  lv_obj_set_size(home_root, 800, 480);
  lv_obj_set_pos(home_root, 0, 0);
  lv_obj_set_style_bg_color(home_root, lv_color_hex(0x020906), 0);
  lv_obj_set_style_border_width(home_root, 0, 0);
  lv_obj_set_style_pad_all(home_root, 12, 0);
  lv_obj_clear_flag(home_root, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *hdr = lv_label_create(home_root);
  lv_obj_set_style_text_color(hdr, lv_color_hex(0x36ff98), 0);
  lv_obj_set_style_text_font(hdr, &lv_font_unscii_16, 0);
  lv_label_set_text(hdr, "NIGHT HERON  /  P4+C6");
  lv_obj_set_pos(hdr, 8, 6);

  lv_obj_t *sub = lv_label_create(home_root);
  lv_obj_set_style_text_color(sub, lv_color_hex(0x31885b), 0);
  lv_obj_set_style_text_font(sub, &lv_font_unscii_16, 0);
  lv_label_set_text(sub, "Carousel  |  TERMINAL = wEXP-32 modes 1-26");
  lv_obj_set_pos(sub, 8, 32);

  lv_obj_t *c0 = make_card(home_root, "TERMINAL", "wEXP command UI", true, on_open_terminal);
  lv_obj_set_pos(c0, 20, 70);
  lv_obj_t *c1 = make_card(home_root, "BLE", "Mode 13 inventory", false, nullptr);
  lv_obj_set_pos(c1, 270, 70);
  lv_obj_t *c2 = make_card(home_root, "WIFI", "Mode 14 / 26 STA", false, nullptr);
  lv_obj_set_pos(c2, 520, 70);

  lv_obj_t *c3 = make_card(home_root, "RADIO", "LoRa not on P4", false, nullptr);
  lv_obj_set_pos(c3, 20, 200);
  lv_obj_t *c4 = make_card(home_root, "NETWORK", "C5 / backends", false, nullptr);
  lv_obj_set_pos(c4, 270, 200);
  lv_obj_t *c5 = make_card(home_root, "SYSTEM", "Info / remote", false, nullptr);
  lv_obj_set_pos(c5, 520, 200);

  lv_obj_t *foot = lv_label_create(home_root);
  lv_obj_set_style_text_color(foot, lv_color_hex(0x31885b), 0);
  lv_obj_set_style_text_font(foot, &lv_font_unscii_16, 0);
  lv_label_set_text(foot, "HOME returns here  |  PENDING = not live  |  R01.6.7 baseline");
  lv_obj_set_pos(foot, 8, 440);

  nh_shell_show_home();
}
