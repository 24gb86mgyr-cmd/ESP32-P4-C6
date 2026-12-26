#pragma once
// Bounded BLE observation table for WEXP Mode 13 (ESP32-P4 + C6 Hosted NimBLE).
// Wire from bleEvent DISC handler after main.cpp recovery (PR #12).
// Does not configure NimBLE pools; does not perform HCI setup.

#include <string.h>
#include <stdio.h>
#include <stdint.h>

namespace BleMode13 {

constexpr unsigned kMaxDevices = 32;
constexpr unsigned kNameCap = 32;

struct Device {
  uint8_t addr[6];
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
  bool full;
};

inline void clear(Table &t) {
  memset(&t, 0, sizeof t);
}

inline int find(Table &t, const uint8_t addr[6]) {
  for (unsigned i = 0; i < t.size; ++i) {
    if (memcmp(t.items[i].addr, addr, 6) == 0) return (int)i;
  }
  return -1;
}

// Insert or update by address. name may be empty.
inline void observe(Table &t, const uint8_t addr[6], int8_t rssi,
                    const char *name, uint32_t now_ms) {
  ++t.reports;
  int idx = find(t, addr);
  if (idx < 0) {
    if (t.size >= kMaxDevices) {
      t.full = true;
      return;
    }
    idx = (int)t.size++;
    Device &d = t.items[idx];
    memcpy(d.addr, addr, 6);
    d.rssi = d.rssi_min = d.rssi_max = rssi;
    d.count = 1;
    d.name[0] = 0;
    d.last_ms = now_ms;
    if (name && name[0]) {
      strncpy(d.name, name, kNameCap - 1);
      d.name[kNameCap - 1] = 0;
    }
    return;
  }
  Device &d = t.items[idx];
  d.rssi = rssi;
  if (rssi < d.rssi_min) d.rssi_min = rssi;
  if (rssi > d.rssi_max) d.rssi_max = rssi;
  if (d.count < 0xfffe) ++d.count;
  d.last_ms = now_ms;
  if (name && name[0] && !d.name[0]) {
    strncpy(d.name, name, kNameCap - 1);
    d.name[kNameCap - 1] = 0;
  }
}

// Write lines into caller buffer. Returns bytes written (excluding NUL).
inline int formatList(const Table &t, char *out, size_t cap) {
  if (!out || cap < 8) return 0;
  int pos = snprintf(out, cap, "[BLE] devices %u/%u reports=%u%s\n",
                     t.size, kMaxDevices, t.reports, t.full ? " FULL" : "");
  for (unsigned i = 0; i < t.size && pos > 0 && (size_t)pos + 40 < cap; ++i) {
    const Device &d = t.items[i];
    pos += snprintf(out + pos, cap - (size_t)pos,
                    "%u %02X:%02X:%02X:%02X:%02X:%02X %+d dBm n=%u %s\n",
                    i + 1,
                    d.addr[5], d.addr[4], d.addr[3], d.addr[2], d.addr[1], d.addr[0],
                    (int)d.rssi, (unsigned)d.count,
                    d.name[0] ? d.name : "(unnamed)");
  }
  return pos;
}

}  // namespace BleMode13
