#pragma once

#include <stddef.h>

class CarouselModel {
public:
    static constexpr size_t count = 12;

    size_t selected() const { return selected_; }
    bool showingDetail() const { return detail_; }

    const char *name() const {
        static const char *const names[count] = {
            "TERMINAL", "NEXUS", "SENTINEL", "NETWORK", "MESH", "FILES",
            "4CAST", "PULSE", "TEXT", "VISION", "LAB", "SYSTEM"
        };
        return names[selected_];
    }

    void previous() { selected_ = (selected_ + count - 1) % count; }
    void next() { selected_ = (selected_ + 1) % count; }

    // Returns true only when the existing terminal should be shown.
    bool open() {
        if (selected_ == 0) return true;
        detail_ = true;
        return false;
    }

    void back() { detail_ = false; }

private:
    size_t selected_ = 0;
    bool detail_ = false;
};
