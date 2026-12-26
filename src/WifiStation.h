#pragma once

#include <Arduino.h>

bool wifiStationCommand(const String &verb, const String &args, String &output);
String wifiStationStatus();
String wifiStationUpdate();
