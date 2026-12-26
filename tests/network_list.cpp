#include "../src/NetworkList.h"
#include <cassert>
#include <cstdio>

int main() {
    static NetworkList list;
    list.add("", -5);
    list.add(nullptr, -6);
    assert(list.size() == 0);
    list.add("Office", -73);
    list.add("Office", -64);
    list.add("Office", -78);
    list.add("office", -64);
    list.add("Guest", -55);
    list.sort();
    assert(list.size() == 3 && list.pages() == 1);
    assert(!std::strcmp(list[0].name, "Guest"));
    assert(!std::strcmp(list[1].name, "Office") && list[1].signal == -64);
    list.reset();
    list.add("01234567890123456789012345678901", -70);
    list.add("012345678901234567890123456789012", -70);
    assert(list.size() == 1);
    for (int i=0; i<300; ++i) {
        char name[16];
        std::snprintf(name, sizeof(name), "Test%d", i);
        list.add(name, -80);
        if (i==6) assert(list.pages()==1);
        if (i==7) assert(list.pages()==2);
    }
    list.sort();
    assert(list.size()==256 && list.pages()==32);
    list.reset();
    assert(list.size()==0 && list.pages()==0);
}
