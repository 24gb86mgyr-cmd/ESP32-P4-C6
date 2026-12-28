#pragma once
#include <Arduino.h>
// Foreground methods; only HostSync/HostReset run on the existing NimBLE host.
void nhNexusLoad();
void nhNexusConfigureSecurity();
void nhNexusHostSync(uint8_t ownAddr);
void nhNexusHostReset();
bool nhNexusOwnsRadio();
bool nhNexusReady();
bool nhNexusAutoWanted();
bool nhNexusArmBoot();
bool nhNexusCommand(const String &args,String &out);
String nhNexusUpdate();
String nhNexusLinkStatus();

uint32_t nhNexusPrompt(uint32_t &digits);
bool nhNexusAnswer(uint32_t prompt,bool matches);
bool nhNexusEnrolled();
const char *nhNexusBadge();
