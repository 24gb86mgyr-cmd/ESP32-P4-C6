#include "../src/CarouselShell.h"
#include <cassert>
#include <cstring>

static void flush(lv_disp_drv_t *driver, const lv_area_t *, lv_color_t *) {
    lv_disp_flush_ready(driver);
}

static void terminal(void *context) {
    ++*static_cast<int *>(context);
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
    assert(lv_disp_drv_register(&driver));

    lv_obj_t *screen = lv_scr_act();
    lv_obj_t *input = lv_textarea_create(screen);
    lv_textarea_set_text(input, "unfinished command");
    int returns = 0;
    CarouselShell shell;
    assert(shell.create(screen, terminal, &returns));
    lv_obj_t *overlay = lv_obj_get_child(screen, -1);
    assert(lv_obj_has_flag(overlay, LV_OBJ_FLAG_HIDDEN));
    shell.show();
    assert(!lv_obj_has_flag(overlay, LV_OBJ_FLAG_HIDDEN));
    lv_obj_t *name = lv_obj_get_child(overlay, 1);
    lv_obj_t *status = lv_obj_get_child(overlay, 2);
    lv_obj_t *previous = lv_obj_get_child(overlay, 4);
    lv_obj_t *open = lv_obj_get_child(overlay, 5);
    lv_obj_t *next = lv_obj_get_child(overlay, 6);
    lv_obj_t *back = lv_obj_get_child(overlay, 7);
    assert(std::strcmp(lv_label_get_text(name), "TERMINAL") == 0);

    lv_event_send(next, LV_EVENT_CLICKED, nullptr);
    assert(std::strcmp(lv_label_get_text(name), "NEXUS") == 0);
    assert(std::strcmp(lv_label_get_text(status), "UNAVAILABLE") == 0);
    lv_event_send(open, LV_EVENT_CLICKED, nullptr);
    assert(returns == 0 && !lv_obj_has_flag(back, LV_OBJ_FLAG_HIDDEN));
    lv_event_send(back, LV_EVENT_CLICKED, nullptr);
    lv_event_send(previous, LV_EVENT_CLICKED, nullptr);
    lv_textarea_add_text(input, " plus update");
    lv_event_send(open, LV_EVENT_CLICKED, nullptr);
    assert(returns == 1 && lv_obj_has_flag(overlay, LV_OBJ_FLAG_HIDDEN));
    assert(std::strcmp(lv_textarea_get_text(input), "unfinished command plus update") == 0);
    shell.show();
    assert(!lv_obj_has_flag(overlay, LV_OBJ_FLAG_HIDDEN));
    shell.destroy();
    assert(std::strcmp(lv_textarea_get_text(input), "unfinished command plus update") == 0);
}
