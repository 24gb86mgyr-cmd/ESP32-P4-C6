// Host regression for NhSharedDict.h — expanded coverage
// g++ -std=c++17 -Isrc tests/parity_shared_dict_test.cpp -o /tmp/parity_dict && /tmp/parity_dict
#include "../src/nh_port/NhSharedDict.h"
#include <cassert>
#include <cstdio>
#include <cstring>

static void expect(const char* in, const char* expected) {
    char buf[128];
    snprintf(buf, sizeof buf, "%s", in);
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, expected));
}

int main() {
    char buf[128];

    // Normalize
    assert(NHShared::normalize("help", buf, sizeof buf));
    assert(!strcmp(buf, "HELP"));
    assert(NHShared::normalize("  m   14  ", buf, sizeof buf));
    assert(!strcmp(buf, "M 14"));

    // Core aliases
    expect("h", "HELP");
    expect("d", "DICT");
    expect("a", "ALIASES");
    expect("sys", "SYSTEM");
    expect("mem", "MEMORY");
    expect("up", "UPTIME");
    expect("pwr", "POWER");
    expect("net", "NETINFO");
    expect("cap", "CAPS");
    expect("hl", "HEALTH");
    expect("st", "SELFTEST");
    expect("ch", "CHRONOS");
    expect("les", "LAB EVIDENCE STATUS");
    expect("lef", "LAB EVIDENCE SNAPSHOT");
    expect("lep 3", "LAB EVIDENCE PAGE 3");
    expect("m 14", "MODE 14");
    expect("4c 02129", "4CAST 02129");
    expect("4c", "4CAST");

    // Special forms from ADV baseline
    expect("ALS", "DICT");
    expect("ALIAS", "DICT");
    expect("WEXP P", "C5 PING");
    expect("WEXP", "C5 INFO");
    expect("?", "HELP");
    expect("ls", "DICT");

    // Argument preservation
    expect("lep 1", "LAB EVIDENCE PAGE 1");
    expect("m 26", "MODE 26");

    // Malformed / edge
    snprintf(buf, sizeof buf, "");
    assert(NHShared::expand(buf, sizeof buf)); // empty stays empty or normalizes safely
    snprintf(buf, sizeof buf, "   ");
    assert(NHShared::expand(buf, sizeof buf));

    // Unknown stays as-is after normalize
    snprintf(buf, sizeof buf, "unknowncmd");
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, "UNKNOWNCMD"));

    printf("NhSharedDict expanded host tests PASS\n");
    return 0;
}
