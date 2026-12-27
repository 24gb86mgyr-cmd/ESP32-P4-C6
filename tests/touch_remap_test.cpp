/* Host test: landscape touch remap (lx=py, ly=479-px). */
#include <cassert>
#include <cstdio>
static const int NATIVE_W = 480, NATIVE_H = 800, LV_HOR = 800, LV_VER = 480;
static void map_touch(int px, int py, int *lx_out, int *ly_out) {
  if (px < 0) px = 0; else if (px >= NATIVE_W) px = NATIVE_W - 1;
  if (py < 0) py = 0; else if (py >= NATIVE_H) py = NATIVE_H - 1;
  int lx = py;
  int ly = (NATIVE_W - 1) - px;
  if (lx < 0) lx = 0; else if (lx >= LV_HOR) lx = LV_HOR - 1;
  if (ly < 0) ly = 0; else if (ly >= LV_VER) ly = LV_VER - 1;
  *lx_out = lx; *ly_out = ly;
}
int main() {
  int lx, ly;
  map_touch(0, 0, &lx, &ly); assert(lx == 0 && ly == 479);
  map_touch(479, 0, &lx, &ly); assert(lx == 0 && ly == 0);
  map_touch(0, 799, &lx, &ly); assert(lx == 799 && ly == 479);
  map_touch(479, 799, &lx, &ly); assert(lx == 799 && ly == 0);
  map_touch(240, 400, &lx, &ly); assert(lx == 400 && ly == 239);
  std::printf("touch_remap_test: OK\n");
  return 0;
}
