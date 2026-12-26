#include "../src/NhShell.h"

#include <cassert>
#include <cstring>

static lv_obj_t *keyboard;
static bool keyboard_visible;

static void restore_layout() {
    if (keyboard_visible && nh_shell_is_terminal())
        lv_obj_clear_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
}

static void flush(lv_disp_drv_t *driver, const lv_area_t *, lv_color_t *) {
    lv_disp_flush_ready(driver);
}

int main() {
    lv_init();
    static lv_color_t pixels[800];
    static lv_disp_draw_buf_t buffer;
    lv_disp_draw_buf_init(&buffer, pixels, nullptr, 800);
    static lv_disp_drv_t driver;
    lv_disp_drv_init(&driver);
    driver.hor_res = 800;
    driver.ver_res = 480;
    driver.draw_buf = &buffer;
    driver.flush_cb = flush;
    lv_disp_drv_register(&driver);

    lv_obj_t *screen = lv_scr_act();
    lv_obj_t *title = lv_label_create(screen);
    lv_obj_t *toggle = lv_btn_create(screen);
    lv_obj_t *out = lv_textarea_create(screen);
    lv_obj_t *prompt = lv_label_create(screen);
    lv_obj_t *input = lv_textarea_create(screen);
    keyboard = lv_obj_create(screen);
    lv_textarea_set_text(out, "existing output");
    lv_textarea_set_text(input, "pending command");
    lv_label_set_text(prompt, "WIFI>");
    nh_shell_install(screen, title, toggle, out, prompt, input, keyboard, restore_layout);

    lv_obj_t *home_button = lv_obj_get_child(screen, -2);
    lv_obj_t *home = lv_obj_get_child(screen, -1);
    lv_obj_t *terminal_card = lv_obj_get_child(home, 2);
    assert(!nh_shell_is_terminal());
    assert(lv_obj_has_flag(out, LV_OBJ_FLAG_HIDDEN));
    assert(!lv_obj_has_flag(home, LV_OBJ_FLAG_HIDDEN));
    lv_obj_update_layout(screen);
    for (int i = 2; i <= 4; ++i) {
        lv_obj_t *card = lv_obj_get_child(home, i);
        assert(lv_obj_get_x(card) >= 0);
        assert(lv_obj_get_x(card) + lv_obj_get_width(card) <= 800);
    }

    lv_event_send(terminal_card, LV_EVENT_CLICKED, nullptr);
    assert(nh_shell_is_terminal());
    assert(lv_obj_has_flag(home, LV_OBJ_FLAG_HIDDEN));
    assert(!lv_obj_has_flag(out, LV_OBJ_FLAG_HIDDEN));
    assert(lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN));
    keyboard_visible = true;
    restore_layout();
    lv_event_send(home_button, LV_EVENT_CLICKED, nullptr);
    assert(!nh_shell_is_terminal());
    assert(lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN));
    restore_layout();
    assert(lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN));
    lv_textarea_set_text(out, "updated while home");
    lv_event_send(terminal_card, LV_EVENT_CLICKED, nullptr);
    assert(nh_shell_is_terminal());
    assert(!lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN));
    assert(!std::strcmp(lv_textarea_get_text(out), "updated while home"));
    assert(!std::strcmp(lv_textarea_get_text(input), "pending command"));
    assert(!std::strcmp(lv_label_get_text(prompt), "WIFI>"));
    keyboard_visible = false;
    lv_event_send(home_button, LV_EVENT_CLICKED, nullptr);
    restore_layout();
    lv_event_send(terminal_card, LV_EVENT_CLICKED, nullptr);
    assert(lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN));
}
