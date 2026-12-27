#include <cassert>
#include <cstring>
#include <cstdio>
static const char *kIds[] = {"TERMINAL", "BLE", "WIFI", "RADIO", "NETWORK", "SYSTEM"};
int main() {
  assert(sizeof(kIds)/sizeof(kIds[0]) == 6);
  assert(std::strcmp(kIds[0], "TERMINAL") == 0);
  std::printf("nh_shell_meta_test: OK\n");
  return 0;
}
