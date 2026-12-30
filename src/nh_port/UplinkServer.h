#pragma once
// Early boot entropy initialization; called before Wi-Fi/display/ADC setup.
// With no local credential header this compiles to a disabled transport.
void nhUplinkServerBegin();
// Foreground only. Evaluate local revoke and worker faults before keyboard tick.
void nhUplinkServerPump();
void nhUplinkServerCancel();
bool nhUplinkServerAvailable();
void nhUplinkServerBeforeDrain();
