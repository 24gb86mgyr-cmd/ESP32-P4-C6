#pragma once
#include "LinkWire.h"
// Early boot entropy initialization; called before Wi-Fi/display/ADC setup.
// With no local credential header this compiles to a disabled transport.
void nhUplinkServerBegin();
// Foreground only. Evaluate local revoke and worker faults before keyboard tick.
void nhUplinkServerPump();
void nhUplinkServerCancel();
// Foreground mirror egress. Returns false when no session is active; the
// caller keeps its own bounded snapshot and retries when the link returns.
bool nhUplinkServerPushDisplay(const NHLink::Display& row);
// Drop queued mirror rows for the active session. Does not close the session
// or discard keyboard input. A row already inside the TLS send cannot be recalled.
void nhUplinkServerRevokeDisplay();
bool nhUplinkServerAvailable();
void nhUplinkServerBeforeDrain();
