#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiServer.h>
#include <Preferences.h>
#include <mbedtls/md.h>
#include <esp_random.h>
#include <inttypes.h>

#if __has_include("UplinkLocal.h")
#include "UplinkLocal.h"
#else
#include "../UplinkLocal.example.h"
#endif

bool nh_p4_open_module(unsigned one_based_index);
unsigned nh_p4_current_module();

namespace NHP4Control {
constexpr uint16_t PORT = 8792;
constexpr size_t LINE_CAP = 112;
constexpr uint32_t IO_TIMEOUT_MS = 1200;

inline int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

inline bool decodeKey(const char *text, uint8_t out[32]) {
    if (!text || strlen(text) != 64) return false;
    uint8_t nonzero = 0;
    for (size_t i = 0; i < 32; ++i) {
        const int hi = hexDigit(text[2 * i]);
        const int lo = hexDigit(text[2 * i + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = uint8_t((hi << 4) | lo);
        nonzero |= out[i];
    }
    return nonzero != 0;
}

inline void hexLower(const uint8_t *bytes, size_t count, char *out) {
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < count; ++i) {
        out[i * 2] = digits[bytes[i] >> 4];
        out[i * 2 + 1] = digits[bytes[i] & 15];
    }
    out[count * 2] = 0;
}

inline bool mac(const uint8_t key[32], const char *message, char out[65]) {
    uint8_t digest[32];
    const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (!md || mbedtls_md_hmac(md, key, 32,
            reinterpret_cast<const unsigned char *>(message), strlen(message), digest) != 0) {
        return false;
    }
    hexLower(digest, sizeof digest, out);
    memset(digest, 0, sizeof digest);
    return true;
}

inline bool constantEqual(const char *a, const char *b, size_t n) {
    unsigned diff = 0;
    for (size_t i = 0; i < n; ++i) diff |= uint8_t(a[i]) ^ uint8_t(b[i]);
    return diff == 0;
}

inline bool readLine(WiFiClient &client, char *out, size_t cap) {
    size_t used = 0;
    const uint32_t started = millis();
    while (uint32_t(millis() - started) < IO_TIMEOUT_MS && used + 1 < cap) {
        while (client.available() && used + 1 < cap) {
            const int c = client.read();
            if (c == '\n') {
                if (used && out[used - 1] == '\r') --used;
                out[used] = 0;
                return used != 0;
            }
            if (c < 32 || c > 126) return false;
            out[used++] = char(c);
        }
        if (!client.connected()) return false;
        delay(2);
    }
    return false;
}

class Server {
    WiFiServer server_{PORT};
    uint8_t key_[32]{};
    bool enabled_ = false;
    uint64_t last_counter_ = 0;
    uint8_t last_module_ = 0;

    static bool validOperation(const char *operation, size_t &module) {
        if (!strcmp(operation, "STATUS")) { module = 0; return true; }
        if (strncmp(operation, "MODULE_", 7)) return false;
        static const char *ids[] = {"terminal","wexp","nfc","radio","ble","system","wifi","settings","nexus","sentinel","mesh","lab"};
        for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); ++i) {
            if (!strcmp(operation + 7, ids[i])) { module = i + 1; return true; }
        }
        return false;
    }

    void handle(WiFiClient client) {
        client.setNoDelay(true);
        uint8_t random[16];
        char nonce[33], hello[48], request[LINE_CAP + 1];
        esp_fill_random(random, sizeof random);
        hexLower(random, sizeof random, nonce);
        memset(random, 0, sizeof random);
        snprintf(hello, sizeof hello, "NHPC1 %s\n", nonce);
        if (client.print(hello) != strlen(hello) || !readLine(client, request, sizeof request)) {
            client.stop();
            return;
        }
        char version[8]{}, macText[65]{}, operation[32]{}, extra[2]{};
        uint64_t counter = 0;
        if (sscanf(request, "%7s %" SCNu64 " %31s %64s %1s", version, &counter,
                   operation, macText, extra) != 4 || strcmp(version, "NHPC1") ||
            counter == 0 || strlen(macText) != 64) {
            client.println("ERR INVALID");
            client.stop();
            return;
        }
        size_t module = 0;
        if (!validOperation(operation, module)) {
            client.println("ERR OP");
            client.stop();
            return;
        }
        char canonical[180], expected[65];
        const int n = snprintf(canonical, sizeof canonical, "NHPC1|%s|%" PRIu64 "|%s",
                               nonce, counter, operation);
        if (n <= 0 || size_t(n) >= sizeof canonical || !mac(key_, canonical, expected) ||
            !constantEqual(macText, expected, 64)) {
            client.println("ERR AUTH");
            client.stop();
            return;
        }
        if (counter <= last_counter_) {
            client.println("ERR REPLAY");
            client.stop();
            return;
        }
        Preferences prefs;
        if (!prefs.begin("nh-p4ctl", false)) {
            client.println("ERR STORAGE");
            client.stop();
            return;
        }
        const bool saved = prefs.putULong64("counter", counter) == sizeof counter;
        if (!saved) {
            prefs.end();
            client.println("ERR STORAGE");
            client.stop();
            return;
        }
        prefs.end();
        last_counter_ = counter;
        if (module) {
            const bool opened = ::nh_p4_open_module(unsigned(module));
            if (opened) {
                Preferences state;
                if (!state.begin("nh-p4ctl", false) ||
                    state.putUChar("module", uint8_t(module)) != sizeof(uint8_t)) {
                    state.end();
                    client.println("ERR STORAGE");
                    client.stop();
                    return;
                }
                state.end();
                last_module_ = uint8_t(module);
            }
            client.printf(opened ? "OK MODULE %u\n" : "ERR BUSY\n", unsigned(module));
        } else {
            client.printf("OK STATUS MODULE=%u UPTIME=%lu COUNTER=%llu\n",
                          last_module_,
                          static_cast<unsigned long>(millis() / 1000),
                          static_cast<unsigned long long>(last_counter_));
        }
        client.stop();
    }

public:
    bool begin() {
        enabled_ = decodeKey(NH_P4_CONTROL_KEY, key_);
        Preferences prefs;
        if (prefs.begin("nh-p4ctl", true)) {
            last_counter_ = prefs.getULong64("counter", 0);
            last_module_ = prefs.getUChar("module", 0);
            prefs.end();
            if (last_module_ > 12) last_module_ = 0;
        }
        if (enabled_) server_.begin();
        return enabled_;
    }

    void tick() {
        if (!enabled_) return;
        WiFiClient client = server_.available();
        if (client) handle(client);
    }

    bool enabled() const { return enabled_; }
};

}  // namespace NHP4Control
