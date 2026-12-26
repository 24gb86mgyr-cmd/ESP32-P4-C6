#pragma once
// Bounded BLE observation inventory for WEXP Mode 13 (P4 + C6 Hosted NimBLE).
// Thread-safe only when the caller holds the mutex around observe/format/clear.

#include <string.h>
#include <stdio.h>
#include <stdint.h>

namespace BleMode13 {

constexpr unsigned kMaxDevices = 32;
constexpr unsigned kNameCap = 32;

struct Device {
  uint8_t addr[6];
  uint8_t addr_type;   // BLE_ADDR_* (0=public, 1=random, 2=public_id, 3=random_id)
  int8_t rssi;
  int8_t rssi_min;
  int8_t rssi_max;
  uint16_t count;
  char name[kNameCap];
  uint32_t last_ms;
};

struct Table {
  Device items[kMaxDevices];
  unsigned size;
  unsigned reports;
  unsigned dropped_full;   // reports dropped because table full
  unsigned dropped_bad;    // rejected (null addr / invalid)
  bool full;
};

inline void clear(Table &t) {
  memset(&t, 0, sizeof t);
}

// Sanitize and copy advertisement name; returns bytes written excluding NUL.
inline size_t copyName(char *dst, size_t dstCap, const uint8_t *src, size_t srcLen) {
  if (!dst || dstCap == 0) return 0;
  dst[0] = 0;
  if (!src || srcLen == 0) return 0;
  size_t n = srcLen;
  if (n >= dstCap) n = dstCap - 1;
  for (size_t i = 0; i < n; ++i) {
    const uint8_t c = src[i];
    dst[i] = (c >= 32 && c <= 126) ? (char)c : '?';
  }
  dst[n] = 0;
  return n;
}

inline int find(Table &t, const uint8_t addr[6], uint8_t addr_type) {
  for (unsigned i = 0; i < t.size; ++i) {
    if (t.items[i].addr_type == addr_type &&
        memcmp(t.items[i].addr, addr, 6) == 0) {
      return (int)i;
    }
  }
  return -1;
}

inline void observe(Table &t, const uint8_t addr[6], uint8_t addr_type,
                    int8_t rssi, const uint8_t *name, size_t nameLen,
                    uint32_t now_ms) {
  if (!addr) {
    ++t.dropped_bad;
    return;
  }
  ++t.reports;
  int idx = find(t, addr, addr_type);
  if (idx < 0) {
    if (t.size >= kMaxDevices) {
      t.full = true;
      ++t.dropped_full;
      return;
    }
    idx = (int)t.size++;
    Device &d = t.items[idx];
    memcpy(d.addr, addr, 6);
    d.addr_type = addr_type;
    d.rssi = d.rssi_min = d.rssi_max = rssi;
    d.count = 1;
    d.last_ms = now_ms;
    d.name[0] = 0;
    copyName(d.name, kNameCap, name, nameLen);
    return;
  }
  Device &d = t.items[idx];
  d.rssi = rssi;
  if (rssi < d.rssi_min) d.rssi_min = rssi;
  if (rssi > d.rssi_max) d.rssi_max = rssi;
  if (d.count < 0xfffe) ++d.count;
  d.last_ms = now_ms;
  if (name && nameLen && !d.name[0])
    copyName(d.name, kNameCap, name, nameLen);
}

inline const char *addrTypeStr(uint8_t t) {
  switch (t) {
    case 0: return "PUB";
    case 1: return "RND";
    case 2: return "PID";
    case 3: return "RID";
    default: return "???";
  }
}

// Safe list formatter: never writes past cap; truncates cleanly with marker.
inline int formatList(const Table &t, char *out, size_t cap) {
  if (!out || cap < 2) return 0;
  out[0] = 0;
  int pos = snprintf(out, cap,
                     "[BLE] devices %u/%u reports=%u drop_full=%u drop_bad=%u%s\n",
                     t.size, kMaxDevices, t.reports, t.dropped_full, t.dropped_bad,
                     t.full ? " FULL" : "");
  if (pos < 0) {
    out[0] = 0;
    return 0;
  }
  if ((size_t)pos >= cap) {
    out[cap - 1] = 0;
    return (int)cap - 1;
  }
  for (unsigned i = 0; i < t.size; ++i) {
    const Device &d = t.items[i];
    char line[96];
    int n = snprintf(line, sizeof line,
                     "%u %02X:%02X:%02X:%02X:%02X:%02X %s %+d dBm n=%u %s\n",
                     i + 1,
                     d.addr[5], d.addr[4], d.addr[3], d.addr[2], d.addr[1], d.addr[0],
                     addrTypeStr(d.addr_type), (int)d.rssi, (unsigned)d.count,
                     d.name[0] ? d.name : "(unnamed)");
    if (n < 0) break;
    if ((size_t)n >= sizeof line) n = (int)sizeof line - 1;
    if ((size_t)pos + (size_t)n + 8 >= cap) {
      (void)snprintf(out + pos, cap - (size_t)pos, "...\n");
      break;
    }
    memcpy(out + pos, line, (size_t)n);
    pos += n;
    out[pos] = 0;
  }
  return pos;
}

}  // namespace BleMode13
