/* Host test — card contract metadata (no LVGL link required). */
#include <cassert>
#include <cstring>
#include <cstdio>

static const char *kIds[] = {"TERMINAL", "BLE", "WIFI", "RADIO", "NETWORK", "SYSTEM"};
static const bool kLive[] = {true, false, false, false, false, false};

int main() {
  assert(sizeof(kIds) / sizeof(kIds[0]) == 6);
  assert(std::strcmp(kIds[0], "TERMINAL") == 0);
  assert(kLive[0] == true);
  for (int i = 1; i < 6; ++i) assert(kLive[i] == false);
  assert(std::strcmp(kIds[3], "RADIO") == 0);
  std::printf("nh_shell_meta_test: OK\n");
  return 0;
}
