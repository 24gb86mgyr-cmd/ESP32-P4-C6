#include "WifiProfilePick.h"
#include <cstdio>
int main() {
    if (wifiProfilePick(false, false) != 0) return 1;
    if (wifiProfilePick(true, false) != 1) return 2;
    if (wifiProfilePick(false, true) != 2) return 3;
    if (wifiProfilePick(true, true) != 2) return 4;
    return 0;
}
