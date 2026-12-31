// Host regression for NhSharedDict.h — namespaced integration coverage
// g++ -std=c++17 -Isrc tests/parity_shared_dict_test.cpp -o /tmp/parity_dict && /tmp/parity_dict
#include "../src/nh_port/NhSharedDict.h"
#include <cassert>
#include <cstdio>
#include <cstring>

static void expect(const char* in, const char* expected) {
    char buf[256];
    snprintf(buf, sizeof buf, "%s", in);
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, expected));
}

static void expectNs(const char* in, const char* expected) {
    char buf[256];
    snprintf(buf, sizeof buf, "%s", in);
    assert(NHShared::expandNamespaced(buf, sizeof buf));
    assert(!strcmp(buf, expected));
}

int main() {
    char buf[256];

    // Normalize
    assert(NHShared::normalize("help", buf, sizeof buf));
    assert(!strcmp(buf, "HELP"));
    assert(NHShared::normalize("  m   14  ", buf, sizeof buf));
    assert(!strcmp(buf, "M 14"));

    // Core aliases (unprefixed)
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

    // Special forms
    expect("ALS", "DICT");
    expect("ALIAS", "DICT");
    expect("WEXP P", "C5 PING");
    expect("WEXP", "C5 INFO");
    expect("?", "HELP");
    expect("ls", "DICT");

    // ARGUS six cases — namespaced (closes integration gap)
    expectNs("NH SYS", "NH SYSTEM");
    expectNs("NH 4C 02129", "NH 4CAST 02129");
    expectNs("NH WEXP P", "NH C5 PING");
    expectNs("NH NET", "NH NETINFO");
    expectNs("NH H", "NH HELP");
    expectNs("NH LEP 3", "NH LAB EVIDENCE PAGE 3");

    // Argument preservation
    expect("lep 1", "LAB EVIDENCE PAGE 1");
    expect("m 26", "MODE 26");

    // Unknown stays as-is after normalize
    snprintf(buf, sizeof buf, "unknowncmd");
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, "UNKNOWNCMD"));

    // Truncation check
    char longcmd[300];
    memset(longcmd, 'A', 299);
    longcmd[299] = 0;
    assert(!NHShared::expandNamespaced(longcmd, sizeof longcmd)); // too long for work buffer

    printf("NhSharedDict namespaced host tests PASS (six ARGUS cases closed)\n");
    return 0;
}
