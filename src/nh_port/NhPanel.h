#pragma once
#include <Arduino.h>
#include <lvgl.h>

// View-only instrument panels. All commands use the existing Terminal
// dispatcher; no radio, socket, NVS, touch, or LVGL task is created here.
using NhPanelDispatch = void (*)(const char *);
void nhPanelInstall(lv_obj_t *screen, NhPanelDispatch dispatch);
bool nhPanelOpen(unsigned index); // shell card 1..5
void nhPanelDeactivate(); // for shell navigation, no recursive call
void nhPanelAppend(const String &line);
void nhPanelTick();
