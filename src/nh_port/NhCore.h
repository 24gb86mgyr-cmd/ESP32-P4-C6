#pragma once
// SPDX-License-Identifier: MIT
// P4-specific implementation of the portable PHOSPHOR evidence/diagnostic contract.
#include "EdgeEvidence.h"
#include "C5Frame.h"
#include "NhSharedDict.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdint>

namespace NHP4 {
struct Reply {
    char *data;
    size_t capacity, used = 0;
    Reply(char *buffer, size_t size) : data(buffer), capacity(size) {
        if (capacity) data[0] = 0;
    }
    void add(const char *format, ...) {
        if (!capacity || used >= capacity - 1) return;
        va_list ap;
        va_start(ap, format);
        const int n = vsnprintf(data + used, capacity - used, format, ap);
        va_end(ap);
        if (n > 0) used += size_t(n) < capacity - used ? size_t(n) : capacity - used - 1;
    }
};

struct Metrics {
    uint64_t monotonicUs = 0;
    uint32_t heap = 0, heapMin = 0, heapLargest = 0, psram = 0;
    uint32_t flash = 0, app = 0, cpuMhz = 0, reset = 0;
    uint32_t faults = 0;
    bool wifi = false, bleActive = false, c5Fresh = false;
    uint8_t c5Failures = 0;
};

struct Capability { const char *id; const char *route; const char *detail; };
// Registry follows the ADV shared modules, then its extras and NH services.
// A compiled command is not proof of a working external peripheral.
static constexpr Capability capabilities[] = {
    {"TERMINAL", "LOCAL", "existing WEXP-32 shell / USB / aliases / history"},
    {"WEXP", "C5 / TARGET REQUIRED", "framed read-only diagnostics, explicit requests"},
    {"NFC", "EXTERNAL / PENDING", "ADV Grove NFC hardware is not on P4"},
    {"RADIO", "EXTERNAL / PENDING", "SX1262 LoRa and GNSS require a backend"},
    {"BLE", "C6 / EXISTING", "Mode 13; runtime qualification by JANUS"},
    {"SYSTEM", "LOCAL", "NH SYSTEM, MEMORY, UPTIME, HEALTH, POWER, SELFTEST, CHRONOS"},
    {"NETWORK", "C6 / EXISTING", "Mode 14 Wi-Fi station; no ADV radio assumptions"},
    {"SETTINGS", "PARTIAL", "existing WEXP controls; ADV display/idle settings pending"},
    {"ZIGBEE/THREAD", "C5 / TARGET REQUIRED", "NH MESH CAPS, STATUS and inventory; jobs not wired"},
    {"MESHCORE", "EXTERNAL / PENDING", "ADV LoRa pager/chat requires remote radio service"},
    {"DICTIONARY", "LOCAL", "existing alias/manual and NH HELP"},
    {"EVIDENCE", "LOCAL / RAM", "ADV-compatible sampled ring, frozen pages and USB export"},
    {"4CAST", "NEXUS / HOST REQUIRED", "ADV 4C2 forecast via private NEXUS; optional C5 legacy verb"},
    {"NEXUS", "PARTIAL", "4CAST HTTP client; WATCHTOWER status requires authenticated transport"},
    {"SENTINEL", "C5 / TARGET REQUIRED", "read-only bridge status; no configuration changes"},
    {"LAB", "PARTIAL", "USB evidence commands; full ADV contract not advertised"},
    {"SSH", "PENDING", "ADV SSH keyboard and Pi session are not a P4 transport"},
    {"ALEXANDRIA/ATHENA", "PENDING", "NEXUS/HERMES remain external services"},
};
constexpr size_t capabilityCount = sizeof capabilities / sizeof capabilities[0];

// Explicit fixed-purpose read-only commands. No shell passthrough, signed mutations,
// remote key provisioning, scans or radio-job starts in this first P4 bridge.
static constexpr const char *c5Commands[] = {
    "PING","INFO","STATUS","VERSION","MEMORY","UPTIME","CAPS","NETINFO",
    "CHANNEL","TIME","BRIDGE STATUS","COMMANDS","MESH CAPS","MESH STATUS",
    "MESH ZB DEVICES","MESH ZB NEIGHBORS","MESH ZB REPORTS",
    "MESH TH NEIGHBORS","MESH TH ROUTERS","MESH TH ADDRS","MESH TH BR"
};
inline bool c5Allowed(const char *cmd) {
    if (!cmd) return false;
    for (auto entry : c5Commands) if (!strcmp(cmd, entry)) return true;
    if (strncmp(cmd,"4CAST ",6) || strlen(cmd) != 11) return false;
    for (unsigned i=6;i<11;++i) if(cmd[i]<'0'||cmd[i]>'9') return false;
    return true;
}
inline bool privateTarget(const char *text, uint8_t out[4]) {
    if (!text) return false;
    uint8_t tmp[4]{};
    for (unsigned i=0;i<4;++i) {
        unsigned val=0, digits=0;
        while (*text>='0' && *text<='9') {
            if (++digits>3) return false;
            val=val*10+unsigned(*text++-'0');
        }
        if (!digits || val>255) return false;
        tmp[i]=uint8_t(val);
        if (i<3 && *text++!='.') return false;
    }
    if (*text || tmp[3]==0 || tmp[3]==255) return false;
    const bool local=tmp[0]==10 || (tmp[0]==172 && tmp[1]>=16 && tmp[1]<=31)
                               || (tmp[0]==192 && tmp[1]==168);
    if (!local) return false;
    memcpy(out,tmp,4);
    return true;
}

inline bool containsNoCase(const char *hay, const char *needle) {
    const size_t n = strlen(needle);
    if (!n) return true;
    for (; *hay; ++hay) {
        size_t i = 0;
        while (i < n && hay[i]) {
            char a = hay[i], b = needle[i];
            if (a >= 'a' && a <= 'z') a = char(a - 32);
            if (b >= 'a' && b <= 'z') b = char(b - 32);
            if (a != b) break;
            ++i;
        }
        if (i == n) return true;
    }
    return false;
}
inline const char *dictName(const NHShared::Command &c) {
    return strncmp(c.name, "LAB ", 4) ? c.name : c.name + 4;
}

// Mode selection changes terminal state owned by the foreground shell. The shell
// registers this; without it NH MODE reports selection as unavailable.
using ModeHook = bool (*)(unsigned mode, Reply &out);

class Core {
public:
    NH::EvidenceJournal journal;
    ModeHook modeHook = nullptr;
    void begin(uint32_t boot) { journal.boot=boot?boot:1; }
    void tick(const Metrics &m) {
        NH::EvidenceSample s;
        s.ms=m.monotonicUs/1000;
        s.heap=m.heap;
        s.faults=m.faults;
        s.flags=uint16_t((m.wifi?NH::WifiUp:0)|(m.bleActive?NH::BleActive:0)|
                         (m.c5Fresh?NH::C5Online|NH::PeerFresh:0));
        s.c5Failures=m.c5Failures;
        journal.sample(s);
    }
    void meta(Reply &out) const {
        out.add("EDGE_EVIDENCE=1 BOOT=%08lX SNAP=%lu COUNT=%u PAGES=%u DROPPED=%lu\n",
            (unsigned long)journal.boot,(unsigned long)journal.generation,journal.frozenCount,
            journal.pages(),(unsigned long)journal.frozenDropped);
    }
    static void row(Reply &out, const NH::EvidenceRecord &r) {
        out.add("EV|%lu|%llu|%lu|%u|%u|%lu|%lu|%u|%u|%u\n",
            (unsigned long)r.seq,(unsigned long long)r.ms,(unsigned long)r.heap,
            unsigned(r.adc),unsigned(r.flags),(unsigned long)r.faults,(unsigned long)r.packets,
            unsigned(r.satellites),unsigned(r.c5Failures),unsigned(r.surveyCount));
    }
    bool execute(const char *cmd, const Metrics &m, Reply &out) {
        if (!cmd) return false;
        if (!strcmp(cmd,"NH HELP")) {
            out.add("NIGHT HERON / P4\nNH CAPS | NH SYSTEM | NH MEMORY | NH UPTIME\n"
                    "NH HEALTH | NH POWER | NH SELFTEST | NH CHRONOS | NH NETINFO\n"
                    "NH MODE [1-26|name] | NH DICT [text] | NH ALIASES\n"
                    "LAB EVIDENCE STATUS | SNAPSHOT | PAGE 1-8 | EXPORT\n"
                    "NH C5 TARGET <private IPv4> | NH C5 LINK | PING | STATUS\n"
                    "NH C5 RESULT | CANCEL | NH MESH CAPS | STATUS\n"
                    "NH 4CAST HOST <private IPv4> | <ZIP> [C/F] | STATUS | CANCEL\n"
                    "NH MESH ZB DEVICES | NEIGHBORS | REPORTS\n"
                    "NH MESH TH NEIGHBORS | ROUTERS | ADDRS | BR\n");
        } else if (const char* modeArgs=NHShared::canonicalModeArgs(cmd)) {
            if (!*modeArgs) {
                out.add("MODES\n");
                for (unsigned i=0;i<NHShared::modeCount;++i) out.add("%u. %s\n",i+1,NHShared::modeNames[i]);
                out.add("Use NH MODE <1-26|name>\n");
            } else if (const unsigned v=NHShared::modeNumber(modeArgs)) {
                if (!modeHook) out.add("ERR mode selection unavailable\n");
                else if (!modeHook(v,out)) out.add("ERR mode %u not selected\n",v);
            } else out.add("ERR mode 1-26 or name\n");
        } else if (!strcmp(cmd,"NH DICT")||!strncmp(cmd,"NH DICT ",8)) {
            const char *query=cmd[7]?cmd+8:"";
            unsigned found=0;
            out.add("NH DICTIONARY | name | short | detail\n");
            for (const auto &c:NHShared::coreDictionary) {
                if (!containsNoCase(c.name,query)&&!containsNoCase(c.alias,query)&&!containsNoCase(c.detail,query)) continue;
                out.add("%s | %s | %s\n",dictName(c),c.alias,c.detail);
                ++found;
            }
            if (!strcmp(query,"C5")) {
                for (auto c5:c5Commands) out.add("C5 %s | read-only via NH C5\n",c5);
                found+=unsigned(sizeof c5Commands/sizeof c5Commands[0]);
            }
            if (!found) out.add("No dictionary match.\n");
        } else if (!strcmp(cmd,"NH ALIASES")) {
            out.add("NH SHORT FORMS | short = command\n");
            for (const auto &c:NHShared::coreDictionary) out.add("%s = %s\n",c.alias,dictName(c));
            out.add("? = HELP | ALS, ALIAS, LS, MAN = DICT\n"
                    "WEXP = C5 INFO | WEXP C|I|S|V|P|D\n"
                    "Terminal shortcuts are separate: use alias without NH.\n");
        } else if (!strcmp(cmd,"NH CAPS")||!strcmp(cmd,"NH MODULES")) {
            for (const auto &c:capabilities)
                out.add("%s | %s | %s\n",c.id,c.route,c.detail);
        } else if (!strcmp(cmd,"NH SYSTEM")||!strcmp(cmd,"NH STATUS")) {
            out.add("ESP32-P4 / WEXP-32\nCPU_MHZ=%lu FLASH_BYTES=%lu APP_BYTES=%lu RESET=%lu\n"
                    "WIFI=%s C5_FRAME_PING=%s BLE_SCAN=%s\n",
                (unsigned long)m.cpuMhz,(unsigned long)m.flash,(unsigned long)m.app,(unsigned long)m.reset,
                m.wifi?"ASSOCIATED":"NOT ASSOCIATED",m.c5Fresh?"FRESH":"UNVERIFIED",
                m.bleActive?"ACTIVE":"NOT OBSERVED");
        } else if (!strcmp(cmd,"NH MEMORY")) {
            out.add("HEAP_FREE=%lu HEAP_MIN=%lu INTERNAL_LARGEST=%lu PSRAM_FREE=%lu bytes\n",
                (unsigned long)m.heap,(unsigned long)m.heapMin,(unsigned long)m.heapLargest,(unsigned long)m.psram);
        } else if (!strcmp(cmd,"NH UPTIME")) {
            out.add("%llu s\n",(unsigned long long)(m.monotonicUs/1000000));
        } else if (!strcmp(cmd,"NH CHRONOS")) {
            out.add("MONOTONIC_US=%llu\nBoot-relative; not UTC or exchange latency.\n",
                (unsigned long long)m.monotonicUs);
        } else if (!strcmp(cmd,"NH HEALTH")||!strcmp(cmd,"NH SELFTEST")) {
            out.add("Passive snapshot; no bus/RF probe.\nRESET=%lu HEAP_FREE=%lu C5=%s WIFI=%s BLE=%s\n"
                    "NFC=NOT PRESENT LORA=NO LOCAL DRIVER GNSS=NO LOCAL DRIVER\n",
                (unsigned long)m.reset,(unsigned long)m.heap,m.c5Fresh?"FRAMED PING":"UNVERIFIED",
                m.wifi?"ASSOCIATED":"NOT ASSOCIATED",m.bleActive?"SCAN ACTIVE":"NOT OBSERVED");
        } else if (!strcmp(cmd,"NH POWER")) {
            out.add("BATTERY_PCT=N/A CHARGE=N/A VBUS_MV=N/A CPU_LOAD=N/A\nCPU_MHZ=%lu UPTIME=%llu s\n"
                    "No P4 battery/charge driver is qualified.\n",
                (unsigned long)m.cpuMhz,(unsigned long long)(m.monotonicUs/1000000));
        } else if (!strcmp(cmd,"LAB EVIDENCE STATUS")||!strcmp(cmd,"NH EVIDENCE STATUS")) {
            out.add("EDGE_EVIDENCE=1 LIVE_COUNT=%u LIVE_DROPPED=%lu\n",
                     journal.count,(unsigned long)journal.dropped);
            meta(out);
        } else if (!strcmp(cmd,"LAB EVIDENCE SNAPSHOT")||!strcmp(cmd,"NH EVIDENCE SNAPSHOT")) {
            tick(m); journal.capture(); meta(out);
        } else if (!strcmp(cmd,"LAB EVIDENCE EXPORT")||!strcmp(cmd,"NH EVIDENCE EXPORT")) {
            // At most 64 rows, each <= 92 bytes, plus bounded metadata.
            // Require a complete buffer: never emit a partially valid archive.
            if(out.capacity < 6144) {out.add("ERR evidence export buffer too small\n");return true;}
            tick(m); journal.capture(); meta(out);
            for(unsigned i=0;i<journal.frozenCount;++i) row(out,journal.frozen[i]);
            out.add("EDGE_EVIDENCE_END BOOT=%08lX SNAP=%lu COUNT=%u\n",
                    (unsigned long)journal.boot,(unsigned long)journal.generation,journal.frozenCount);
        } else if (!strcmp(cmd,"LAB EVIDENCE PAGE")||!strcmp(cmd,"NH EVIDENCE PAGE")) {
            out.add("Usage: NH EVIDENCE PAGE <1-8>\n");
        } else if (!strncmp(cmd,"LAB EVIDENCE PAGE ",18)||!strncmp(cmd,"NH EVIDENCE PAGE ",17)) {
            unsigned page=0;
            if (!NH::evidencePage(cmd+(cmd[0]=='L'?18:17),page)) {
                out.add("ERR evidence page 1-8\n"); return true;
            }
            if (!journal.generation||page>journal.pages()) {
                out.add("ERR evidence snapshot page unavailable\n"); return true;
            }
            meta(out); out.add("PAGE=%u\n",page);
            for(unsigned i=0;i<NH::EvidenceJournal::PAGE;++i) {
                const auto *r=journal.pageRow(page,i);
                if(!r) break;
                row(out,*r);
            }
        } else return false;
        return true;
    }
};
}
