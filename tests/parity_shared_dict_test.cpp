// Host regression for NhSharedDict.h — normalized combined-namespace rejection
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

static void expectReject(const char* in) {
    char buf[256];
    snprintf(buf, sizeof buf, "%s", in);
    assert(!NHShared::expandNamespaced(buf, sizeof buf));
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
    expect("sys", "SYSTEM");
    expect("net", "NETINFO");
    expect("lep 3", "LAB EVIDENCE PAGE 3");
    expect("les", "LAB EVIDENCE STATUS");
    expect("lef", "LAB EVIDENCE SNAPSHOT");
    expect("m 14", "MODE 14");
    expect("4c 02129", "4CAST 02129");
    expect("WEXP P", "C5 PING");

    // Namespaced — prior cases
    expectNs("NH SYS", "NH SYSTEM");
    expectNs("NH 4C 02129", "NH 4CAST 02129");
    expectNs("NH WEXP P", "NH C5 PING");
    expectNs("NH NET", "NH NETINFO");
    expectNs("NH H", "NH HELP");

    // Evidence short aliases
    expectNs("NH LEP 3", "NH EVIDENCE PAGE 3");
    expectNs("NH LES", "NH EVIDENCE STATUS");
    expectNs("NH LEF", "NH EVIDENCE SNAPSHOT");

    // Combined namespace rejected (exact)
    expectReject("NH LAB EVIDENCE PAGE 3");
    expectReject("NH LAB EVIDENCE STATUS");
    expectReject("NH LAB EVIDENCE SNAPSHOT");

    // Mixed-case and repeated-whitespace variations also rejected
    expectReject("nh lab evidence page 3");
    expectReject("NH  LAB   EVIDENCE  PAGE  3");
    expectReject("Nh Lab Evidence Status");
    expectReject("  nh   lab   evidence   snapshot  ");

    // Unprefixed evidence remains LAB form
    expect("lep 1", "LAB EVIDENCE PAGE 1");

    // Unknown
    snprintf(buf, sizeof buf, "unknowncmd");
    assert(NHShared::expand(buf, sizeof buf));
    assert(!strcmp(buf, "UNKNOWNCMD"));

    printf("NhSharedDict normalized rejection tests PASS\n");
    return 0;
}
