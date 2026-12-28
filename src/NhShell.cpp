// Night Heron Home shell — JANUS. Keeps R01.6.x Terminal intact as module 0.
#include "NhShell.h"
#include "nh_port/NhPanel.h"

#include <Arduino.h>
#include <cstdio>

namespace {

constexpr unsigned kCardCount = 6;

struct CardDef {
  const char *id;
  const char *detail;
  bool live;
};

// Indices are part of the public contract (nh_shell_card_id / _live).
static const CardDef kCards[kCardCount] = {
    {"TERMINAL", "wEXP-32 modes 1-26", true},
    {"BLE", "Mode 13 inventory", false},
    {"WIFI", "Mode 14 / 26 STA", false},
    {"RADIO", "LoRa not on P4", false},
    {"NETWORK", "C5 / backends", false},
    {"SYSTEM", "Info / remote", false},
};

lv_obj_t *network_badge = nullptr;
lv_obj_t *home_root = nullptr;
lv_obj_t *home_btn = nullptr;
lv_obj_t *term_title = nullptr;
lv_obj_t *term_toggle = nullptr;
lv_obj_t *term_out = nullptr;
lv_obj_t *term_prompt = nullptr;
lv_obj_t *term_in = nullptr;
lv_obj_t *term_kb = nullptr;
nh_shell_layout_fn layout_cb = nullptr;
bool terminal_visible = false;
bool installed = false;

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
    if (h)
      lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else
      lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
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

void on_open_module(lv_event_t *e) {
  nhPanelOpen(static_cast<unsigned>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e))));
}

void on_home(lv_event_t *e) {
  LV_UNUSED(e);
  nh_shell_show_home();
}

// Fixed positions keep text inside the 800x480 landscape display.
lv_obj_t *label_at(lv_obj_t *parent, const char *text, int x, int y,
                   const lv_font_t *font, uint32_t color) {
  lv_obj_t *label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
  lv_label_set_text(label, text);
  lv_obj_set_pos(label, x, y);
  return label;
}

// Each icon is a set of polylines. Negative coordinates lift the pen.
static const lv_point_t icons[][24] = {
  {{2,5},{37,5},{37,33},{2,33},{2,5},{-1,-1},{8,12},{15,19},{8,26},{-1,-1},{19,26},{30,26},{-1,-1}},
  {{12,8},{30,25},{20,34},{20,2},{30,11},{12,28},{-1,-1}},
  {{2,13},{9,7},{17,4},{24,4},{32,7},{39,13},{-1,-1},{8,20},{15,15},{23,13},{31,16},{34,20},{-1,-1},{15,26},{21,23},{27,26},{-1,-1},{20,31},{23,31},{23,34},{20,34},{20,31},{-1,-1}},
  {{9,34},{20,13},{31,34},{9,34},{-1,-1},{20,13},{20,4},{-1,-1},{5,8},{2,15},{5,22},{-1,-1}},
  {{3,5},{13,5},{13,15},{3,15},{3,5},{-1,-1},{27,22},{37,22},{37,32},{27,32},{27,22},{-1,-1},{13,10},{22,10},{22,27},{27,27},{-1,-1}},
  {{8,6},{32,6},{32,32},{8,32},{8,6},{-1,-1},{14,12},{26,12},{26,26},{14,26},{14,12},{-1,-1}}
};
static const uint32_t accents[] = {
    0x38eaff, 0xf85cdd, 0x62f5ff, 0xffcf57, 0xb888ff, 0x79ff9a
};

void neon_icon(lv_obj_t *parent, unsigned index) {
  lv_obj_t *box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_set_pos(box, 190, 36);
  lv_obj_set_size(box, 42, 38);
  lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE);
  const lv_point_t *points = icons[index];
  // Three strokes give a soft halo around the bright center.
  for (unsigned layer = 0; layer < 3; ++layer) {
    unsigned start = 0;
    for (unsigned j = 0; j < 24; ++j) {
      if (points[j].x < 0 || (points[j].x == 0 && points[j].y == 0)) {
        if (j > start + 1) {
          lv_obj_t *line = lv_line_create(box);
          lv_line_set_points(line, points + start, j - start);
          lv_obj_set_pos(line, 0, 0);
          lv_obj_set_style_line_color(line, lv_color_hex(layer == 2 ? 0xe0ffff : accents[index]), 0);
          lv_obj_set_style_line_width(line, layer == 0 ? 5 : layer == 1 ? 3 : 1, 0);
          lv_obj_set_style_line_opa(line, layer == 0 ? LV_OPA_30 : LV_OPA_COVER, 0);
          lv_obj_set_style_line_rounded(line, true, 0);
        }
        start = j + 1;
        if (points[j].x == 0 && points[j].y == 0) break;
      }
    }
  }
}

lv_obj_t *make_card(lv_obj_t *parent, const CardDef &def, lv_event_cb_t cb,
                    int x, int y, unsigned index) {
  lv_obj_t *btn = lv_btn_create(parent);
  style_card(btn);
  lv_obj_set_size(btn, 248, 142);
  lv_obj_set_pos(btn, x, y);
  lv_obj_set_style_pad_all(btn, 0, 0);
  lv_obj_set_style_radius(btn, 10, 0);
  lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(btn, lv_color_hex(def.live ? 0x09271b : 0x08150f), 0);
  lv_obj_set_style_border_color(btn, lv_color_hex(accents[index]), 0);
  lv_obj_set_style_border_width(btn, def.live ? 2 : 1, 0);
  lv_obj_set_style_bg_color(btn, lv_color_hex(0x100b20), 0);
  lv_obj_set_style_shadow_color(btn, lv_color_hex(accents[index]), 0);
  lv_obj_set_style_shadow_width(btn, def.live ? 12 : 6, 0);
  lv_obj_set_style_shadow_opa(btn, LV_OPA_20, 0);
  if (cb) lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, reinterpret_cast<void *>(uintptr_t(index)));
  else lv_obj_clear_flag(btn, LV_OBJ_FLAG_CLICKABLE);

  char number[8];
  snprintf(number, sizeof(number), "%02u", index + 1);
  label_at(btn, number, 14, 10, &lv_font_unscii_8, def.live ? 0x8bffc1 : 0x579575);
  auto *badge=label_at(btn, def.live ? "READY" : cb ? "OPEN" : "PENDING", 158, 10, &lv_font_unscii_8,
           def.live ? 0x8bffc1 : 0x579575);
  if(index==4)network_badge=badge;
  label_at(btn, def.id, 14, 37, &lv_font_montserrat_20,
           accents[index]);
  // Short descriptions fit even at the largest supported font size.
  static const char *const captions[] = {
      "wEXP-32 terminal", "Mode 13", "Station settings", "Radio tools",
      "Backend links", "Device information"
  };
  label_at(btn, captions[index], 14, 82, &lv_font_montserrat_14, 0x83ad93);
  neon_icon(btn, index);
  if (cb) label_at(btn, "TAP TO OPEN  >", 14, 110, &lv_font_unscii_8, 0x36ff98);
  return btn;
}

void invoke_layout() {
  if (layout_cb) layout_cb();
}

}  // namespace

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
  nhPanelDeactivate();
  set_term_hidden(true);
  lv_obj_clear_flag(home_root, LV_OBJ_FLAG_HIDDEN);
  terminal_visible = false;
  invoke_layout();
}

extern "C" void nh_shell_open_terminal(void) {
  if (!installed || !home_root) return;
  nhPanelDeactivate();
  lv_obj_add_flag(home_root, LV_OBJ_FLAG_HIDDEN);
  set_term_hidden(false);
  if (term_kb) lv_obj_add_flag(term_kb, LV_OBJ_FLAG_HIDDEN);
  terminal_visible = true;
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
  lv_obj_set_style_bg_color(home_root, lv_color_hex(0x090515), 0);
  lv_obj_set_style_bg_opa(home_root, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(home_root, 0, 0);
  lv_obj_set_style_radius(home_root, 0, 0);
  lv_obj_set_style_pad_all(home_root, 0, 0);
  lv_obj_clear_flag(home_root, LV_OBJ_FLAG_SCROLLABLE);

  label_at(home_root, "NIGHT HERON", 18, 10, &lv_font_montserrat_26, 0x6af4ff);
  label_at(home_root, "P4 + C6", 680, 18, &lv_font_unscii_16, 0x65bd86);
  label_at(home_root, "MODULE SELECT", 20, 46, &lv_font_unscii_8, 0x579575);
  lv_obj_t *rule = lv_obj_create(home_root);
  lv_obj_set_pos(rule, 16, 67);
  lv_obj_set_size(rule, 768, 2);
  lv_obj_set_style_bg_color(rule, lv_color_hex(0x783b99), 0);
  lv_obj_set_style_bg_opa(rule, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(rule, 0, 0);
  lv_obj_clear_flag(rule, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(rule, LV_OBJ_FLAG_CLICKABLE);

  for (unsigned i = 0; i < kCardCount; ++i) {
    make_card(home_root, kCards[i], i == 0 ? on_open_terminal : on_open_module,
              16 + (i % 3) * 260, 82 + (i / 3) * 154, i);
  }

  label_at(home_root, "HOME  /  Return to modules", 18, 420,
           &lv_font_montserrat_14, 0x579575);
  label_at(home_root, "wEXP-32", 680, 420, &lv_font_unscii_16, 0x65bd86);

  installed = true;
  nh_shell_show_home();
}

extern "C" void nh_shell_network_badge(const char *text) {
  if(network_badge && text && strcmp(lv_label_get_text(network_badge),text))
    lv_label_set_text(network_badge,text);
}
