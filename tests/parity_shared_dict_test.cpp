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

    // ARGUS differential cases
    snprintf(buf, sizeof buf, "ALS");
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, "DICT"));

    snprintf(buf, sizeof buf, "ALIAS");
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, "DICT"));

    snprintf(buf, sizeof buf, "A");
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, "ALIASES"));

    snprintf(buf, sizeof buf, "M 14");
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, "MODE 14"));

    snprintf(buf, sizeof buf, "4C 02129");
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, "4CAST 02129"));

    snprintf(buf, sizeof buf, "WEXP P");
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, "C5 PING"));

    printf("NhSharedDict host tests PASS (including ARGUS discrepancies)\n");
    return 0;
}
