#pragma once
#include "LinkSession.h"
#include "LinkWire.h"

// Foreground-only boundary for a future independently authenticated,
// encrypted Wi-Fi transport. No network listener or worker is installed by
// these functions. Offer only if the operator has locally armed pairing;
// the comparison must be bound to the verified peer/channel, not a PIN
// used as the sole authenticator. All functions run in main/LVGL context.
// Foreground-only check; offers consume one locally armed 30-second window.
bool nhUplinkPairingArmed();
bool nhUplinkOfferVerified(uint64_t session, uint32_t comparison);
NHLink::InputResult nhUplinkReceiveVerified(uint64_t session, const uint8_t *frame, size_t length);
bool nhUplinkHeartbeatVerified(uint64_t session);
// Verified navigation for the active session. Must be foreground-only and
// must map each action to an existing module/terminal action.
bool nhUplinkNavVerified(uint64_t session, NHLink::NavAction action);
void nhUplinkDisconnect(uint64_t session);
void nhUplinkTransportFault(uint64_t session);
NHLink::SessionState nhUplinkState();
uint64_t nhUplinkSession();
