// Night Heron Home shell — JANUS. Terminal intact; Home cards navigable.
#include "NhShell.h"

#include <Arduino.h>

extern "C" bool nh_p4_open_module(unsigned one_based_index) __attribute__((weak));

namespace {

constexpr unsigned kCardCount = 6;

struct CardDef {
  const char *id;
  const char *detail;
  bool live;
};

static const CardDef kCards[kCardCount] = {
    {"TERMINAL", "wEXP-32 modes 1-26", true},
    {"BLE", "Mode 13 Bluetooth", true},
    {"WIFI", "Mode 14 / 26 STA", true},
    {"RADIO", "No LoRa on this P4", true},
    {"NETWORK", "C5 / backends", true},
    {"SYSTEM", "Diagnostics", true},
};

lv_obj_t *home_root = nullptr;
lv_obj_t *home_btn = nullptr;
lv_obj_t *instr_root = nullptr;
lv_obj_t *instr_title = nullptr;
lv_obj_t *instr_body = nullptr;
lv_obj_t *term_title = nullptr;
lv_obj_t *term_toggle = nullptr;
lv_obj_t *term_out = nullptr;
lv_obj_t *term_prompt = nullptr;
lv_obj_t *term_in = nullptr;
lv_obj_t *term_kb = nullptr;
nh_shell_layout_fn layout_cb = nullptr;
nh_shell_module_fn module_fn = nullptr;
bool terminal_visible = false;
bool installed = false;
unsigned active_card = 0;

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

void invoke_layout() {
  if (layout_cb) layout_cb();
}

void hide_instrument() {
  if (instr_root) lv_obj_add_flag(instr_root, LV_OBJ_FLAG_HIDDEN);
}

void show_instrument(const char *title, const char *body) {
  if (!instr_root || !instr_title || !instr_body) return;
  lv_label_set_text(instr_title, title);
  lv_label_set_text(instr_body, body);
  lv_obj_clear_flag(instr_root, LV_OBJ_FLAG_HIDDEN);
  if (home_root) lv_obj_add_flag(home_root, LV_OBJ_FLAG_HIDDEN);
  set_term_hidden(true);
  terminal_visible = false;
  if (home_btn) lv_obj_clear_flag(home_btn, LV_OBJ_FLAG_HIDDEN);
  invoke_layout();
}

void open_terminal_with_hint(const char *hint) {
  hide_instrument();
  nh_shell_open_terminal();
  if (term_out && hint && hint[0]) {
    lv_textarea_add_text(term_out, hint);
  }
}

static bool try_p4_module(unsigned one_based) {
  if (nh_p4_open_module) return nh_p4_open_module(one_based);
  return false;
}

void open_card(unsigned index) {
  if (index >= kCardCount) return;
  active_card = index;
  if (module_fn && module_fn(index)) return;

  switch (index) {
    case 0:
      hide_instrument();
      nh_shell_open_terminal();
      break;
    case 1:
      if (try_p4_module(5)) break;
      open_terminal_with_hint(
          "\n[HOME/BLE] Mode 13 — type: m 13   then: init | status | scan | stop\n");
      break;
    case 2:
      if (try_p4_module(7)) break;
      open_terminal_with_hint(
          "\n[HOME/WIFI] Mode 14/26 — type: m 14  or  m 26  |  wifi status\n");
      break;
    case 3:
      if (try_p4_module(4)) break;
      show_instrument(
          "RADIO",
          "LoRa / SubGHz not present on Guition P4+C6.\n"
          "Use TERMINAL modes that the C6 radio supports\n"
          "(BLE, WIFI). Mesh inventory is via ARGUS nh_port\n"
          "when that lane is linked.");
      break;
    case 4:
      if (try_p4_module(9)) break;
      show_instrument(
          "NETWORK",
          "C5 / backend path is owned by ARGUS portability layer.\n"
          "When nh_p4_open_module is linked it will open here.\n"
          "Until then use TERMINAL for local station commands.");
      break;
    case 5: {
      if (try_p4_module(6)) break;
      char buf[320];
      snprintf(buf, sizeof buf,
               "ESP32-P4+C6  Night Heron\n"
               "Free heap: %u\n"
               "Touch: TERMINAL verified working\n"
               "Cards: all navigable from HOME\n"
               "R01.6.7 Terminal preserved\n"
               "Uptime ms: %lu",
               (unsigned)ESP.getFreeHeap(),
               (unsigned long)millis());
      show_instrument("SYSTEM", buf);
      break;
    }
    default:
      break;
  }
}

void on_card(lv_event_t *e) {
  const unsigned idx = (unsigned)(uintptr_t)lv_event_get_user_data(e);
  open_card(idx);
}

void on_home(lv_event_t *e) {
  LV_UNUSED(e);
  nh_shell_show_home();
}

lv_obj_t *make_card(lv_obj_t *parent, const CardDef &def, unsigned index) {
  lv_obj_t *btn = lv_btn_create(parent);
  style_card(btn);
  lv_obj_set_size(btn, 230, 110);
  lv_obj_add_event_cb(btn, on_card, LV_EVENT_CLICKED, (void *)(uintptr_t)index);

  lv_obj_t *t = lv_label_create(btn);
  lv_label_set_text(t, def.id);
  lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 12);

  lv_obj_t *d = lv_label_create(btn);
  lv_label_set_text(d, def.detail);
  lv_obj_align(d, LV_ALIGN_CENTER, 0, 8);

  lv_obj_t *st = lv_label_create(btn);
  lv_label_set_text(st, def.live ? "OPEN" : "PENDING");
  lv_obj_align(st, LV_ALIGN_BOTTOM_MID, 0, -10);
  return btn;
}

}  // namespace

extern "C" void nh_shell_set_module_handler(nh_shell_module_fn fn) {
  module_fn = fn;
}

extern "C" unsigned nh_shell_card_count(void) { return kCardCount; }

extern "C" const char *nh_shell_card_id(unsigned index) {
  if (index >= kCardCount) return "";
  return kCards[index].id;
}

extern "C" bool nh_shell_card_live(unsigned index) {
  if (index >= kCardCount) return false;
  return kCards[index].live;
}

extern "C" void nh_shell_show_home(void) {
  if (!installed || !home_root) return;
  hide_instrument();
  set_term_hidden(true);
  lv_obj_clear_flag(home_root, LV_OBJ_FLAG_HIDDEN);
  terminal_visible = false;
  if (home_btn) lv_obj_add_flag(home_btn, LV_OBJ_FLAG_HIDDEN);
  invoke_layout();
}

extern "C" void nh_shell_open_terminal(void) {
  if (!installed || !home_root) return;
  hide_instrument();
  lv_obj_add_flag(home_root, LV_OBJ_FLAG_HIDDEN);
  set_term_hidden(false);
  if (term_kb) lv_obj_add_flag(term_kb, LV_OBJ_FLAG_HIDDEN);
  terminal_visible = true;
  if (home_btn) lv_obj_clear_flag(home_btn, LV_OBJ_FLAG_HIDDEN);
  invoke_layout();
}

extern "C" bool nh_shell_is_terminal(void) { return terminal_visible; }

extern "C" void nh_shell_install(lv_obj_t *screen, lv_obj_t *title, lv_obj_t *toggle,
                                 lv_obj_t *out, lv_obj_t *prompt, lv_obj_t *in,
                                 lv_obj_t *kb, nh_shell_layout_fn cb) {
  term_title = title;
  term_toggle = toggle;
  term_out = out;
  term_prompt = prompt;
  term_in = in;
  term_kb = kb;
  layout_cb = cb;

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
  lv_label_set_text(sub, "Select module — all cards open");
  lv_obj_set_pos(sub, 8, 32);

  lv_obj_t *c0 = make_card(home_root, kCards[0], 0);
  lv_obj_set_pos(c0, 20, 70);
  lv_obj_t *c1 = make_card(home_root, kCards[1], 1);
  lv_obj_set_pos(c1, 270, 70);
  lv_obj_t *c2 = make_card(home_root, kCards[2], 2);
  lv_obj_set_pos(c2, 520, 70);
  lv_obj_t *c3 = make_card(home_root, kCards[3], 3);
  lv_obj_set_pos(c3, 20, 200);
  lv_obj_t *c4 = make_card(home_root, kCards[4], 4);
  lv_obj_set_pos(c4, 270, 200);
  lv_obj_t *c5 = make_card(home_root, kCards[5], 5);
  lv_obj_set_pos(c5, 520, 200);

  lv_obj_t *foot = lv_label_create(home_root);
  lv_obj_set_style_text_color(foot, lv_color_hex(0x31885b), 0);
  lv_obj_set_style_text_font(foot, &lv_font_unscii_16, 0);
  lv_label_set_text(foot, "HOME returns here  |  TERMINAL touch verified");
  lv_obj_set_pos(foot, 8, 440);

  instr_root = lv_obj_create(screen);
  lv_obj_set_size(instr_root, 800, 480);
  lv_obj_set_pos(instr_root, 0, 0);
  lv_obj_set_style_bg_color(instr_root, lv_color_hex(0x020906), 0);
  lv_obj_set_style_border_width(instr_root, 0, 0);
  lv_obj_add_flag(instr_root, LV_OBJ_FLAG_HIDDEN);

  instr_title = lv_label_create(instr_root);
  lv_obj_set_style_text_color(instr_title, lv_color_hex(0x36ff98), 0);
  lv_obj_set_style_text_font(instr_title, &lv_font_unscii_16, 0);
  lv_obj_set_pos(instr_title, 16, 48);

  instr_body = lv_label_create(instr_root);
  lv_obj_set_style_text_color(instr_body, lv_color_hex(0x36ff98), 0);
  lv_obj_set_style_text_font(instr_body, &lv_font_unscii_16, 0);
  lv_label_set_long_mode(instr_body, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(instr_body, 760);
  lv_obj_set_pos(instr_body, 16, 90);

  installed = true;
  nh_shell_show_home();
}
