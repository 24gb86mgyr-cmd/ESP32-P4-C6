// Host regression for NhSharedDict.h
// g++ -std=c++17 -Isrc tests/parity_shared_dict_test.cpp -o /tmp/parity_dict && /tmp/parity_dict
#include "../src/nh_port/NhSharedDict.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main() {
    char buf[128];
    assert(NHShared::normalize("help", buf, sizeof buf));
    assert(!strcmp(buf, "HELP"));

    snprintf(buf, sizeof buf, "h");
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, "HELP"));

    snprintf(buf, sizeof buf, "lep 1");
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, "LAB EVIDENCE PAGE 1"));

    snprintf(buf, sizeof buf, "sys");
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, "SYSTEM"));

    printf("NhSharedDict host tests PASS\n");
    return 0;
}
