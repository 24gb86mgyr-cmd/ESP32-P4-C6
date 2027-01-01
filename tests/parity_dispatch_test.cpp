// Production-path regression: preparePortCommand (the prefix of nhPortCommand)
// then NHP4::dispatch (the function nhPortCommand calls). nhPortCommand itself is
// not host-linked: it depends on Arduino String, Wi-Fi and FreeRTOS. The forecast
// and C5 bridge owners are counting stand-ins here; they are target-only.
// g++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/parity_dispatch_test.cpp -o /tmp/parity_dispatch && /tmp/parity_dispatch
#include "nh_port/NhCore.h"
#include "nh_port/NhDispatch.h"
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
    assert(prep("nh", "m 14", buf, sizeof buf) == NHShared::PortPrep::Ok);
    assert(!strcmp(NHShared::canonicalModeArgs(buf), "14"));
    expectCmd("nh", "mode", "NH MODE");
    assert(!strcmp(NHShared::canonicalModeArgs("NH MODE"), ""));
    assert(!NHShared::canonicalModeArgs("NH MODEM 14"));
    assert(!NHShared::canonicalModeArgs("MODE 14"));
    assert(!NHShared::canonicalModeArgs(nullptr));
    // NH MODE / DICT / ALIASES / bare LEP are owned by execute, not "unknown".
    static unsigned modeCalls, lastMode;
    core.modeHook = [](unsigned v, Reply& r) { ++modeCalls; lastMode = v; r.add("mode %u\n", v); return true; };
    expectExec(core, m, "nh", "m 14", "NH MODE 14", "mode 14");
    assert(modeCalls == 1 && lastMode == 14);
    expectExec(core, m, "nh", "mode wifi", "NH MODE WIFI", "mode 14");
    expectExec(core, m, "nh", "mode ble", "NH MODE BLE", "mode 13");
    expectExec(core, m, "nh", "mode 27", "NH MODE 27", "ERR mode 1-26 or name");
    expectExec(core, m, "nh", "mode 0", "NH MODE 0", "ERR mode 1-26 or name");
    expectExec(core, m, "nh", "mode 1x", "NH MODE 1X", "ERR mode 1-26 or name");
    assert(modeCalls == 3);
    expectExec(core, m, "nh", "mode", "NH MODE", "14. WIFI");
    { Reply out(text, sizeof text); assert(!core.execute("NH MODEM 14", m, out)); }
    assert(modeCalls == 3);
    core.modeHook = nullptr;
    expectExec(core, m, "nh", "m 14", "NH MODE 14", "ERR mode selection unavailable");

    expectExec(core, m, "nh", "d", "NH DICT", "EVIDENCE PAGE | LEP");
    expectExec(core, m, "nh", "dict mem", "NH DICT MEM", "MEMORY | MEM");
    expectExec(core, m, "nh", "als chrono", "NH DICT CHRONO", "CHRONOS | CH");
    expectExec(core, m, "nh", "dict zzzz", "NH DICT ZZZZ", "No dictionary match.");
    expectExec(core, m, "nh", "wexp d", "NH DICT C5", "C5 PING");
    expectExec(core, m, "nh", "a", "NH ALIASES", "LEP = EVIDENCE PAGE");
    expectExec(core, m, "nh", "aliases", "NH ALIASES", "Terminal shortcuts are separate");

    expectExec(core, m, "nh", "lep", "NH EVIDENCE PAGE", "Usage: NH EVIDENCE PAGE <1-8>");
    expectExec(core, m, "nh", "evidence page", "NH EVIDENCE PAGE", "Usage: NH EVIDENCE PAGE <1-8>");
    expectExec(core, m, "lab", "evidence page", "LAB EVIDENCE PAGE", "Usage: NH EVIDENCE PAGE <1-8>");
    assert(prep("nh", "lab evidence page", buf, sizeof buf) == NHShared::PortPrep::BadExpand);

    // Exactly-once dispatch through NHP4::dispatch, in production order.
    {
        unsigned net = 0, fc = 0, br = 0, met = 0;
        auto run = [&](const char* verb, const char* args) {
            net = fc = br = met = 0;
            char c[256];
            assert(prep(verb, args, c, sizeof c) == NHShared::PortPrep::Ok);
            Reply out(text, sizeof text);
            return NHP4::dispatch(core, c, out,
                [&] { ++net; },
                [&](const char*) { ++met; return m; },
                [&](const char* cmd, Reply& r) {
                    if (strncmp(cmd, "NH 4CAST ", 9)) return false;
                    ++fc; r.add("fc\n"); return true; },
                [&](const char* cmd, Reply& r) {
                    if (strncmp(cmd, "NH C5 ", 6) && strncmp(cmd, "NH MESH ", 8)) return false;
                    ++br; r.add("br\n"); return true; });
        };
        assert(run("nh", "net") == NHP4::Owner::Netinfo && net == 1 && met == 0 && fc == 0 && br == 0);
        assert(run("nh", "mem") == NHP4::Owner::Core && met == 1 && net + fc + br == 0);
        assert(run("nh", "d") == NHP4::Owner::Core && met == 1 && net + fc + br == 0);
        assert(run("nh", "4c 02129") == NHP4::Owner::Forecast && fc == 1 && net + br == 0);
        assert(run("nh", "wexp p") == NHP4::Owner::Bridge && br == 1 && net + fc == 0);
        assert(run("nh", "mesh caps") == NHP4::Owner::Bridge && br == 1);
        assert(run("nh", "nosuchthing") == NHP4::Owner::Unknown && net + fc + br == 0);
        Reply out(text, sizeof text);
        NHP4::dispatch(core, "NH NOSUCH", out, [] {}, [&](const char*) { return m; },
                       [](const char*, Reply&) { return false; }, [](const char*, Reply&) { return false; });
        assert(strstr(text, "ERR unknown NH command"));
    }

    printf("parity dispatch production-path tests PASS\n");
    return 0;
}
