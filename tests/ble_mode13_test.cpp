// Host test for BleMode13 inventory
// g++ -std=c++17 -Isrc -o ble_mode13_test tests/ble_mode13_test.cpp && ./ble_mode13_test
#include "BleMode13.h"
#include <cassert>
#include <cstdio>
#include <cstring>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main() {
  using namespace BleMode13;
  Table t{};
  clear(t);
  CHECK(t.size == 0 && t.reports == 0);

  uint8_t a1[6] = {1,2,3,4,5,6};
  uint8_t a2[6] = {6,5,4,3,2,1};
  const char *nm = "TestDev\x01OK";
  observe(t, a1, 1, -60, (const uint8_t*)nm, strlen(nm), 100);
  CHECK(t.size == 1);
  CHECK(t.items[0].addr_type == 1);
  CHECK(t.items[0].name[0] == 'T');
  CHECK(strchr(t.items[0].name, '\x01') == nullptr);
  CHECK(strchr(t.items[0].name, '?') != nullptr);

  observe(t, a1, 0, -50, (const uint8_t*)"Pub", 3, 200);
  CHECK(t.size == 2);

  observe(t, a1, 1, -55, nullptr, 0, 300);
  CHECK(t.items[0].count == 2);
  CHECK(t.items[0].rssi == -55);

  clear(t);
  for (unsigned i = 0; i < kMaxDevices; ++i) {
    uint8_t a[6] = {(uint8_t)i,0,0,0,0,1};
    observe(t, a, 0, -70, nullptr, 0, i);
  }
  CHECK(t.size == kMaxDevices);
  observe(t, a2, 0, -40, (const uint8_t*)"X", 1, 999);
  CHECK(t.dropped_full >= 1);
  CHECK(t.full);

  observe(t, nullptr, 0, 0, nullptr, 0, 0);
  CHECK(t.dropped_bad >= 1);

  char buf[128];
  memset(buf, 0xAA, sizeof buf);
  int n = formatList(t, buf, 32);
  CHECK(n < 32);
  CHECK(buf[31] == 0 || n < 31);

  char big[2048];
  n = formatList(t, big, sizeof big);
  CHECK(n > 0);
  CHECK(strstr(big, "devices") != nullptr);

  clear(t);
  uint8_t longn[64];
  memset(longn, 'A', sizeof longn);
  observe(t, a1, 0, -10, longn, sizeof longn, 1);
  CHECK(strlen(t.items[0].name) < kNameCap);

  if (fails) {
    std::printf("%d FAIL(s)\n", fails);
    return 1;
  }
  std::printf("ble_mode13_test: OK\n");
  return 0;
}
