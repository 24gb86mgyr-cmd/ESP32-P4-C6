// Production-path regression: preparePortCommand (the prefix of nhPortCommand)
// then NhCore::execute. nhPortCommand itself is not host-linked; it depends on
// Arduino String, Wi-Fi and FreeRTOS. This is the same decision order.
// g++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/parity_dispatch_test.cpp -o /tmp/parity_dispatch && /tmp/parity_dispatch
#include "nh_port/NhCore.h"
#include "nh_port/NhSharedDict.h"
#include <cassert>
#include <cstdio>
#include <cstring>

using NHP4::Core;
using NHP4::Metrics;
using NHP4::Reply;

static NHShared::PortPrep prep(const char* verb, const char* args, char* out, size_t cap) {
    return NHShared::preparePortCommand(verb, args, out, cap);
}

static void expectCmd(const char* verb, const char* args, const char* canonical) {
    char buf[256];
    assert(prep(verb, args, buf, sizeof buf) == NHShared::PortPrep::Ok);
    assert(!strcmp(buf, canonical));
}

static void expectExec(Core& core, const Metrics& m, const char* verb, const char* args,
                       const char* canonical, const char* fragment) {
    char buf[256];
    char text[6144];
    assert(prep(verb, args, buf, sizeof buf) == NHShared::PortPrep::Ok);
    assert(!strcmp(buf, canonical));
    Reply out(text, sizeof text);
    assert(core.execute(buf, m, out));
    assert(strstr(text, fragment));
}

int main() {
    Core core;
    Metrics m;
    m.heap = 12345;
    m.monotonicUs = 1000000;
    core.begin(0xA1234BCD);
    char buf[256];
    char text[6144];

    // Shared aliases reach the handler that owns them.
    expectExec(core, m, "nh", "h", "NH HELP", "LAB EVIDENCE STATUS");
    expectExec(core, m, "nh", "help", "NH HELP", "NH 4CAST HOST");
    expectExec(core, m, "nh", "sys", "NH SYSTEM", "ESP32-P4");
    expectExec(core, m, "nh", "mem", "NH MEMORY", "HEAP_FREE=12345");
    expectExec(core, m, "nh", "up", "NH UPTIME", " s\n");
    expectExec(core, m, "nh", "hl", "NH HEALTH", "Passive snapshot");
    expectExec(core, m, "nh", "st", "NH SELFTEST", "NFC=NOT PRESENT");
    expectExec(core, m, "nh", "cap", "NH CAPS", "EVIDENCE");
    expectExec(core, m, "nh", "les", "NH EVIDENCE STATUS", "EDGE_EVIDENCE=1");
    expectExec(core, m, "nh", "lef", "NH EVIDENCE SNAPSHOT", "BOOT=A1234BCD");
    expectExec(core, m, "lab", "evidence status", "LAB EVIDENCE STATUS", "LIVE_COUNT=");

    // Argument preserved through to the page parser.
    expectExec(core, m, "nh", "lep 3", "NH EVIDENCE PAGE 3", "ERR evidence snapshot page unavailable");
    expectExec(core, m, "nh", "  lep   3  ", "NH EVIDENCE PAGE 3", "ERR evidence snapshot page unavailable");
    expectExec(core, m, "nh", "lep 9", "NH EVIDENCE PAGE 9", "ERR evidence page 1-8");
    expectExec(core, m, "lab", "evidence page 3", "LAB EVIDENCE PAGE 3", "ERR evidence snapshot page unavailable");

    // HELP from the alias and the canonical verb is the same body.
    char helpAlias[6144], helpCanon[6144];
    {
        Reply a(helpAlias, sizeof helpAlias);
        Reply b(helpCanon, sizeof helpCanon);
        assert(prep("nh", "h", buf, sizeof buf) == NHShared::PortPrep::Ok);
        assert(core.execute(buf, m, a));
        assert(core.execute("NH HELP", m, b));
        assert(!strcmp(helpAlias, helpCanon));
        assert(strstr(helpCanon, "LAB EVIDENCE STATUS | SNAPSHOT | PAGE 1-8"));
        assert(!strstr(helpCanon, "NFC SCAN"));
    }

    // Forms the handler must not accept.
    assert(prep("nh", "lab evidence page 3", buf, sizeof buf) == NHShared::PortPrep::BadExpand);
    assert(prep("nh", "  Lab   Evidence   Page   3", buf, sizeof buf) == NHShared::PortPrep::BadExpand);
    assert(prep("nh", "LAB EVIDENCE STATUS", buf, sizeof buf) == NHShared::PortPrep::BadExpand);
    assert(prep("NH", "help", buf, sizeof buf) == NHShared::PortPrep::Ignore);
    assert(prep("lab", "lep 3", buf, sizeof buf) == NHShared::PortPrep::Ignore);
    assert(prep("wifi", "scan", buf, sizeof buf) == NHShared::PortPrep::Ignore);
    assert(prep(nullptr, "h", buf, sizeof buf) == NHShared::PortPrep::Ignore);

    char bad[] = {'h', '\n', 0};
    assert(prep("nh", bad, buf, sizeof buf) == NHShared::PortPrep::BadExpand);

    char longArgs[300];
    memset(longArgs, 'A', 253);
    longArgs[253] = 0;
    assert(prep("nh", longArgs, buf, sizeof buf) == NHShared::PortPrep::TooLong);
    memset(longArgs, 'B', 252);
    longArgs[252] = 0;
    assert(prep("nh", longArgs, buf, sizeof buf) == NHShared::PortPrep::Ok);
    assert(strlen(buf) == 255);

    // Canonicalized, but not owned by execute. forecast/bridge still own these.
    expectCmd("nh", "4c 02129", "NH 4CAST 02129");
    { Reply out(text, sizeof text); assert(!core.execute("NH 4CAST 02129", m, out)); }
    expectCmd("nh", "wexp p", "NH C5 PING");
    { Reply out(text, sizeof text); assert(!core.execute("NH C5 PING", m, out)); }
    expectCmd("nh", "net", "NH NETINFO");
    { Reply out(text, sizeof text); assert(!core.execute("NH NETINFO", m, out)); }
    expectCmd("nh", "m 14", "NH MODE 14");
    { Reply out(text, sizeof text); assert(!core.execute("NH MODE 14", m, out)); }
    assert(prep("nh", "m 14", buf, sizeof buf) == NHShared::PortPrep::Ok);
    assert(!strcmp(NHShared::canonicalModeArgs(buf), "14"));
    expectCmd("nh", "mode", "NH MODE");
    assert(!strcmp(NHShared::canonicalModeArgs("NH MODE"), ""));
    assert(!NHShared::canonicalModeArgs("NH MODEM 14"));
    assert(!NHShared::canonicalModeArgs("MODE 14"));
    assert(!NHShared::canonicalModeArgs(nullptr));
    expectCmd("nh", "a", "NH ALIASES");
    expectExec(core, m, "nh", "a", "NH ALIASES", "NH LEP = NH EVIDENCE PAGE");
    expectCmd("nh", "d", "NH DICT");
    expectExec(core, m, "nh", "d", "NH DICT", "NH MODE (M)");
    expectExec(core, m, "nh", "d LEP", "NH DICT LEP", "NH EVIDENCE PAGE (LEP)");
    expectExec(core, m, "nh", "dict UNKNOWN", "NH DICT UNKNOWN", "No matching");
    expectCmd("nh", "lep", "NH EVIDENCE PAGE");
    expectExec(core, m, "nh", "lep", "NH EVIDENCE PAGE", "ERR usage: NH EVIDENCE PAGE 1-8");

    printf("parity dispatch production-path tests PASS\n");
    return 0;
}
