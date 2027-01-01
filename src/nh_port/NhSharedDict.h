// Shared Night Heron command normalization and dictionary helpers.
// Extracted for dual use on ADV (S3) and P4 without replacing either interpreter.
// Source of truth remains firmware/R03.0/src/CommandDictionary.h on ADV.
// Coordinate with GH-CP to avoid competing implementations.
#pragma once
#include <cstring>
#include <cstdio>
#include <cstdint>

namespace NHShared {
struct Command { const char* name; const char* alias; const char* detail; };

static constexpr Command coreDictionary[] = {
    {"HELP", "H", "Plain-English basics and scoped help"},
    {"DICT", "D", "Search the command dictionary"},
    {"ALIASES", "A", "Shortcuts first, then built-in short forms"},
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
    {"MODE", "M", "Compatibility modes and numbers"},
    {"4CAST", "4C", "Weather from NEXUS; bare or five-digit ZIP"},
};

// P4 mode directory shared by the terminal shell and the NH MODE command.
static constexpr unsigned modeCount = 26;
static constexpr const char* modeNames[modeCount] = {
    "HIZ","1WIRE","UART","HDUART","I2C","SPI","2WIRE","3WIRE","DIO","LED","INFRARED","USB",
    "BLUETOOTH","WIFI","JTAG","I2S","CAN","ETHERNET","SUBGHZ","RFID","RF24","FM","CELL","LORA",
    "EXPANDER","WEXP"};

// Accepts a number 1-26, a mode name, or BLE (alias of 13). Case-insensitive; 0 = invalid.
inline unsigned modeNumber(const char* text) {
    if (!text || !*text) return 0;
    char up[16];
    size_t n = 0;
    for (; text[n]; ++n) {
        if (n + 1 >= sizeof up) return 0;
        char c = text[n];
        up[n] = (c >= 'a' && c <= 'z') ? char(c - 32) : c;
    }
    up[n] = 0;
    if (!strcmp(up, "BLE")) return 13;
    bool digits = true;
    unsigned v = 0;
    for (size_t i = 0; i < n; ++i) {
        if (up[i] < '0' || up[i] > '9') { digits = false; break; }
        v = v * 10 + unsigned(up[i] - '0');
    }
    if (digits) return (v >= 1 && v <= modeCount) ? v : 0;
    for (unsigned i = 0; i < modeCount; ++i)
        if (!strcmp(up, modeNames[i])) return i + 1;
    return 0;
}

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

inline bool expand(char* cmd, size_t size) {
    char normalized[256]{};
    if (!normalize(cmd, normalized, sizeof normalized)) return false;
    const char* name = normalized;
    const char* tail = "";
    if (!strcmp(normalized, "?")) name = "HELP";
    else if (!strcmp(normalized, "ALIAS") || !strcmp(normalized, "ALS")) name = "DICT";
    else if (!strncmp(normalized, "ALIAS ", 6) &&
             strncmp(normalized, "ALIAS LIST", 10) &&
             strncmp(normalized, "ALIAS SET", 9) &&
             strncmp(normalized, "ALIAS DEL", 9)) {
        name = "DICT"; tail = normalized + 5;
    }
    else if (!strncmp(normalized, "ALS ", 4)) { name = "DICT"; tail = normalized + 3; }
    else if (!strcmp(normalized, "LS")) name = "DICT";
    else if (!strcmp(normalized, "MAN") || !strncmp(normalized, "MAN ", 4)) {
        name = "DICT"; tail = normalized + 3;
    }
    else if (!strcmp(normalized, "WEXP")) name = "C5 INFO";
    else if (!strncmp(normalized, "WEXP ", 5)) {
        const char* sub = normalized + 5;
        if (!strcmp(sub, "C") || !strcmp(sub, "CONNECT")) name = "CONNECT";
        else if (!strcmp(sub, "I") || !strcmp(sub, "INFO")) name = "C5 REMOTE INFO";
        else if (!strcmp(sub, "S")) name = "C5 STATUS";
        else if (!strcmp(sub, "V")) name = "C5 VERSION";
        else if (!strcmp(sub, "P")) name = "C5 PING";
        else if (!strcmp(sub, "D") || !strcmp(sub, "DICT") || !strcmp(sub, "HELP")) {
            name = "DICT"; tail = " C5";
        }
        else { name = "C5"; tail = normalized + 4; }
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

// Namespace-aware expansion. Normalizes case and whitespace first, rejects
// combined NH LAB EVIDENCE forms, then expands short aliases to NhCore forms.
inline bool expandNamespaced(char* cmd, size_t size) {
    if (!cmd || !size) return false;

    char normalized[256]{};
    if (!normalize(cmd, normalized, sizeof normalized)) return false;

    bool hadPrefix = false;
    const char* body = normalized;
    if (!strncmp(normalized, "NH ", 3)) {
        hadPrefix = true;
        body = normalized + 3;
    }

    // Reject combined namespace on the normalized form before expansion.
    if (hadPrefix && !strncmp(body, "LAB EVIDENCE", 12)) return false;

    char work[256]{};
    if (snprintf(work, sizeof work, "%s", body) >= (int)sizeof work) return false;
    if (!expand(work, sizeof work)) return false;

    // Reconcile evidence short aliases with NhCore handler using overlap-safe copy.
    if (hadPrefix) {
        if (!strcmp(work, "LAB EVIDENCE STATUS")) {
            memmove(work, "EVIDENCE STATUS", 16);
        } else if (!strcmp(work, "LAB EVIDENCE SNAPSHOT")) {
            memmove(work, "EVIDENCE SNAPSHOT", 18);
        } else if (!strcmp(work, "LAB EVIDENCE PAGE")) {
            memmove(work, "EVIDENCE PAGE", 14);
        } else if (!strncmp(work, "LAB EVIDENCE PAGE ", 18)) {
            const char* rest = work + 18;
            size_t restLen = strlen(rest);
            memmove(work, "EVIDENCE PAGE ", 14);
            memmove(work + 14, rest, restLen + 1);
        }
    }

    int n;
    if (hadPrefix)
        n = snprintf(cmd, size, "NH %s", work);
    else
        n = snprintf(cmd, size, "%s", work);
    return n >= 0 && size_t(n) < size;
}

// Only the canonical NH MODE command is allowed to enter the existing
// foreground shell mode selector. Do not route a failed expansion or a
// similarly named command. The returned pointer borrows the input buffer.
inline const char* canonicalModeArgs(const char* cmd) {
    if (!cmd) return nullptr;
    if (!strcmp(cmd, "NH MODE")) return cmd + 7;
    if (!strncmp(cmd, "NH MODE ", 8)) return cmd + 8;
    return nullptr;
}

// Host-callable prefix of nhPortCommand. Firmware calls this before
// NhCore::execute, forecast, and the C5 bridge. Arduino String stays in NhPort.cpp.
enum class PortPrep { Ignore, Ok, TooLong, BadExpand };

inline PortPrep preparePortCommand(const char* verb, const char* args, char* out, size_t cap) {
    if (!verb || !out || !cap) return PortPrep::Ignore;
    if (strcmp(verb, "nh") && strcmp(verb, "lab")) return PortPrep::Ignore;
    char joined[256];
    int n = (args && args[0])
        ? snprintf(joined, sizeof joined, "%s %s", verb, args)
        : snprintf(joined, sizeof joined, "%s", verb);
    if (n < 0 || size_t(n) >= sizeof joined) return PortPrep::TooLong;
    if (!expandNamespaced(joined, sizeof joined)) return PortPrep::BadExpand;
    if (!strcmp(verb, "lab") && strncmp(joined, "LAB EVIDENCE", 12)) return PortPrep::Ignore;
    n = snprintf(out, cap, "%s", joined);
    if (n < 0 || size_t(n) >= cap) return PortPrep::TooLong;
    return PortPrep::Ok;
}
}
