#pragma once
#include "LinkWire.h"
#include <stdint.h>

namespace NHUplink {
// Foreground-only mapping of ADV navigation onto the existing P4 module
// surface. This owns no widget, dispatcher or transport: it only tracks which
// existing Home card is focused and which existing action should run.
enum class NavEffect : uint8_t {
    None, Focus, Open, Home, Terminal, MirrorOn, MirrorOff
};
class Nav {
    static constexpr unsigned DefaultCards = 6;
    unsigned focus_ = 0, count_ = DefaultCards;
public:
    Nav() = default;
    explicit Nav(unsigned cards) : count_(cards ? cards : 1) {}
    unsigned focus() const { return focus_; }
    unsigned count() const { return count_; }
    void reset() { focus_ = 0; }
    // `opened` is set only for Open; every other effect leaves it untouched.
    NavEffect apply(NHLink::NavAction action, unsigned &opened) {
        switch (action) {
        case NHLink::NavAction::FocusPrev:
            focus_ = (focus_ + count_ - 1) % count_;
            return NavEffect::Focus;
        case NHLink::NavAction::FocusNext:
            focus_ = (focus_ + 1) % count_;
            return NavEffect::Focus;
        case NHLink::NavAction::Open:
            opened = focus_;
            return NavEffect::Open;
        case NHLink::NavAction::Home: return NavEffect::Home;
        case NHLink::NavAction::Terminal: return NavEffect::Terminal;
        case NHLink::NavAction::MirrorOn: return NavEffect::MirrorOn;
        case NHLink::NavAction::MirrorOff: return NavEffect::MirrorOff;
        default: return NavEffect::None;
        }
    }
};
}
