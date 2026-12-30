#pragma once
#include <stdint.h>

namespace NHUplink {
// Foreground-only. Local operator arms one offer; a verified transport still
// has to authenticate the peer and obtain the separate physical consent.
class PairingArm {
    static constexpr uint32_t WindowMs = 30000;
    uint32_t started_ = 0;
    bool armed_ = false;
public:
    void armLocal(uint32_t now) { started_ = now; armed_ = true; }
    void cancel() { armed_ = false; }
    bool armed(uint32_t now) const {
        return armed_ && uint32_t(now - started_) < WindowMs;
    }
    bool consume(uint32_t now) {
        const bool allowed = armed(now);
        cancel(); // Also destroys an expired window.
        return allowed;
    }
};
}
