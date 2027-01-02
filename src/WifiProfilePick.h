#pragma once

// 0 = none, 1 = compiled into the image, 2 = saved on the device.
// A profile entered on the keyboard and saved outranks the image copy.
inline int wifiProfilePick(bool builtinValid, bool savedValid) {
    if (savedValid) return 2;
    if (builtinValid) return 1;
    return 0;
}
