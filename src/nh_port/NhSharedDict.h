// Shared Night Heron command normalization and dictionary helpers.
// Extracted for dual use on ADV (S3) and P4 without replacing either interpreter.
// Source of truth remains firmware/R03.0/src/CommandDictionary.h on ADV.
#pragma once
#include <cstring>
#include <cstdio>
#include <cstdint>

namespace NHShared {
struct Command { const char* name; const char* alias; const char* detail; };

// Minimal subset of high-priority shared commands for parity checks.
// Full dictionary remains on ADV; this is the portable core for P4 reuse.
static constexpr Command coreDictionary[] = {
    {"HELP", "H", "Plain-English basics and scoped help"},
    {"DICT", "D", "Search the command dictionary"},
    {"SYSTEM", "SYS", "Chip, flash and partition details"},
    {"MEMORY", "MEM", "Free heap and headroom"},
    {"UPTIME", "UP", "Seconds since boot"},
    {"POWER", "PWR", "Battery/charge estimate or N/A"},
    {"NETINFO", "NET", "Wi-Fi link and address"},
    {"CAPS", "CAP", "Supported instruments"},
    {"HEALTH", "HL", "Passive subsystem snapshot"},
    {"SELFTEST", "ST", "Readiness check without starting instruments"},
    {"CHRONOS", "CH", "Monotonic clock and C5 RTT"},
    {"LAB EVIDENCE STATUS", "LES", "Live journal count and drops"},
    {"LAB EVIDENCE SNAPSHOT", "LEF", "Freeze journal for readout"},
    {"LAB EVIDENCE PAGE", "LEP", "Read one frozen page (1-8)"},
};

inline bool normalize(const char* raw, char* out, size_t cap) {
    if (!cap) return false;
    size_t n = 0; bool space = true;
    for (; *raw; ++raw) {
        unsigned char c = *raw;
        if (c == ' ' || c == '\t') {
            if (!space) {
                if (n + 1 >= cap) return false;
                out[n++] = ' ';
            }
            space = true;
        } else {
            if (c < 32 || c > 126 || n + 1 >= cap) return false;
            out[n++] = (c >= 'a' && c <= 'z') ? char(c - 32) : char(c);
            space = false;
        }
    }
    if (n && out[n - 1] == ' ') --n;
    out[n] = 0;
    return true;
}

inline bool takesArgs(const char* name) {
    return !strcmp(name, "LAB EVIDENCE PAGE") || !strcmp(name, "DICT") ||
           !strcmp(name, "MODE") || !strcmp(name, "4CAST");
}

// Expand short aliases to canonical form. Returns false on overflow.
inline bool expand(char* cmd, size_t size) {
    char normalized[128]{};
    if (!normalize(cmd, normalized, sizeof normalized)) return false;
    const char* name = normalized;
    const char* tail = "";
    if (!strcmp(normalized, "?")) name = "HELP";
    else if (!strcmp(normalized, "ALIAS") || !strcmp(normalized, "ALS")) name = "DICT";
    else if (!strcmp(normalized, "LS")) name = "DICT";
    else if (!strcmp(normalized, "MAN") || !strncmp(normalized, "MAN ", 4)) {
        name = "DICT"; tail = normalized + 3;
    }
    else {
        for (const auto& c : coreDictionary) {
            size_t len = strlen(c.alias);
            if (!len) continue;
            if (!strcmp(normalized, c.alias) ||
                (takesArgs(c.name) && !strncmp(normalized, c.alias, len) && normalized[len] == ' ')) {
                name = c.name;
                tail = normalized + len;
                break;
            }
        }
    }
    int n = snprintf(cmd, size, "%s%s", name, tail);
    return n >= 0 && size_t(n) < size;
}
}
