#pragma once
#include <Arduino.h>
#include "NhCore.h"

// Must be called from the single foreground LVGL/terminal loop; no LVGL access
// takes place in the module or in its C5 worker.
void nhPortBegin();
void nhPortTick(bool bleActive);
bool nhPortCommand(const String &verb, const String &args, String &output);
// Registers the foreground shell callback that performs NH MODE selection.
void nhPortSetModeHook(NHP4::ModeHook hook);
