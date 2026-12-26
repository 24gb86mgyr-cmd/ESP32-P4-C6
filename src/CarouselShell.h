#pragma once

#include <lvgl.h>
#include "CarouselModel.h"

// All calls, including destruction, must run in the LVGL context.
// The shell overlays parent; it does not create, hide, or replace the terminal.
class CarouselShell {
public:
    using TerminalCallback = void (*)(void *context);

    CarouselShell() = default;
    ~CarouselShell();
    CarouselShell(const CarouselShell &) = delete;
    CarouselShell &operator=(const CarouselShell &) = delete;

    // parent is the existing 800x480 screen. The callback must expose the
    // existing terminal. Returns false if parent/callback is null or already created.
    bool create(lv_obj_t *parent, TerminalCallback terminal, void *context);
    void show();
    void hide();
    void destroy();

private:
    static void event(lv_event_t *event);
    void render();
    lv_obj_t *button(const char *text, int x, int y, int width);

    CarouselModel model_;
    TerminalCallback terminal_ = nullptr;
    void *context_ = nullptr;
    lv_obj_t *root_ = nullptr;
    lv_obj_t *name_ = nullptr;
    lv_obj_t *status_ = nullptr;
    lv_obj_t *description_ = nullptr;
    lv_obj_t *previous_ = nullptr;
    lv_obj_t *next_ = nullptr;
    lv_obj_t *open_ = nullptr;
    lv_obj_t *back_ = nullptr;
};
