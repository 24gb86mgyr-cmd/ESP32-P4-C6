#include "CarouselShell.h"

namespace {
void style(lv_obj_t *object) {
    lv_obj_set_style_bg_color(object, lv_color_hex(0x020906), 0);
    lv_obj_set_style_text_color(object, lv_color_hex(0x36ff98), 0);
    lv_obj_set_style_border_color(object, lv_color_hex(0x31885b), 0);
    lv_obj_set_style_text_font(object, &lv_font_unscii_16, 0);
    lv_obj_set_style_radius(object, 3, 0);
}

void setVisible(lv_obj_t *object, bool visible) {
    if (visible) lv_obj_clear_flag(object, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}
}

CarouselShell::~CarouselShell() {
    destroy();
}

bool CarouselShell::create(lv_obj_t *parent, TerminalCallback terminal, void *context) {
    if (!parent || !terminal || root_) return false;
    terminal_ = terminal;
    context_ = context;
    model_ = CarouselModel();
    root_ = lv_obj_create(parent);
    style(root_);
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_size(root_, 800, 480);
    lv_obj_set_style_pad_all(root_, 0, 0);
    lv_obj_set_style_border_width(root_, 0, 0);
    lv_obj_clear_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(root_, event, LV_EVENT_DELETE, this);

    lv_obj_t *title = lv_label_create(root_);
    lv_label_set_text(title, "WEXP-32  /  MODULES");
    lv_obj_set_pos(title, 24, 20);

    name_ = lv_label_create(root_);
    lv_obj_set_width(name_, 752);
    lv_obj_set_style_text_align(name_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(name_, 24, 115);

    status_ = lv_label_create(root_);
    lv_obj_set_width(status_, 752);
    lv_obj_set_style_text_align(status_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(status_, 24, 168);

    description_ = lv_label_create(root_);
    lv_obj_set_width(description_, 752);
    lv_label_set_long_mode(description_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(description_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(description_, 24, 215);

    previous_ = button("< PREV", 24, 366, 170);
    open_ = button("OPEN", 296, 366, 208);
    next_ = button("NEXT >", 606, 366, 170);
    back_ = button("< MODULES", 296, 366, 208);
    render();
    hide();
    return true;
}

lv_obj_t *CarouselShell::button(const char *text, int x, int y, int width) {
    lv_obj_t *object = lv_btn_create(root_);
    style(object);
    lv_obj_set_style_bg_color(object, lv_color_hex(0x103322), 0);
    lv_obj_set_style_bg_color(object, lv_color_hex(0x286344), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(object, 1, 0);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, 64);
    lv_obj_t *label = lv_label_create(object);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    lv_obj_add_event_cb(object, event, LV_EVENT_CLICKED, this);
    return object;
}

void CarouselShell::event(lv_event_t *event) {
    auto *self = static_cast<CarouselShell *>(lv_event_get_user_data(event));
    lv_obj_t *target = lv_event_get_target(event);
    if (lv_event_get_code(event) == LV_EVENT_DELETE && target == self->root_) {
        self->root_ = nullptr;
        return;
    }
    if (target == self->previous_) self->model_.previous();
    else if (target == self->next_) self->model_.next();
    else if (target == self->back_) self->model_.back();
    else if (target == self->open_ && self->model_.open()) {
        self->hide();
        self->terminal_(self->context_);
        return;
    }
    self->render();
}

void CarouselShell::render() {
    lv_label_set_text(name_, model_.name());
    const bool terminal = model_.selected() == 0;
    lv_label_set_text(status_, terminal ? "IMPLEMENTED / HARDWARE UNVERIFIED" : "UNAVAILABLE");
    lv_label_set_text(description_, terminal
        ? "Opens the existing WEXP terminal."
        : "Not integrated. No simulated or live telemetry.");
    const bool detail = model_.showingDetail();
    setVisible(previous_, !detail);
    setVisible(next_, !detail);
    setVisible(open_, !detail);
    setVisible(back_, detail);
}

void CarouselShell::show() {
    if (!root_) return;
    model_.back();
    render();
    lv_obj_move_foreground(root_);
    setVisible(root_, true);
}

void CarouselShell::hide() {
    if (root_) setVisible(root_, false);
}

void CarouselShell::destroy() {
    if (root_) lv_obj_del(root_);
}
