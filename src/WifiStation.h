#pragma once

#include <Arduino.h>

bool wifiStationCommand(const String &verb, const String &args, String &output);
String wifiStationStatus();
String wifiStationUpdate();

void wifiLoadProfile();
bool wifiCanChangeProfile();
String wifiUseTemporary(const char *ssid, const char *password);

// Cancel only the autonomous boot cycle; never deinitialize C6.
void wifiStationCancelBootJoin();
