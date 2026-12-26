#include "../src/CarouselModel.h"
#include <cassert>
#include <cstring>

int main() {
    CarouselModel model;
    const char *const names[] = {
        "TERMINAL", "NEXUS", "SENTINEL", "NETWORK", "MESH", "FILES",
        "4CAST", "PULSE", "TEXT", "VISION", "LAB", "SYSTEM"
    };
    assert(model.selected() == 0);
    assert(model.open());
    assert(!model.showingDetail());
    model.previous();
    assert(model.selected() == CarouselModel::count - 1);
    model.next();
    for (size_t i = 0; i < CarouselModel::count; ++i) {
        assert(model.selected() == i);
        assert(std::strcmp(model.name(), names[i]) == 0);
        if (i != 0) {
            assert(!model.open());
            assert(model.showingDetail());
            model.back();
            assert(!model.showingDetail());
        }
        model.next();
    }
    assert(model.selected() == 0);
}
