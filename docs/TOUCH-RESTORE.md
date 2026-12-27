# P4 touch restore (JANUS) — 2026-12-27

## Checkpoint
R01.6.7 `main.cpp` blob `023254ba` — **UI unchanged**.

## Root cause hypothesis
`board_p4_touch_init` pulsed GT911 RST, then passed the same RST GPIO into
`esp_lcd_touch_new_i2c_gt911` (second reset, different timing) → panel OK, touch dead.

## Changes
1. BSP: after manual RST pulse, `tp_cfg.rst_gpio_num = -1`.
2. BSP: idempotent `board_p4_touch_init` (safe retry).
3. lvgl_glue: retry once; `touch_ok` / `samples` / `last` / `map_touch`.
4. Host: `tests/touch_remap_test.cpp` corners OK.
5. Optional `-DLVGL_TOUCH_ROT_90` if axes inverted on hardware.

## Apply
```bash
git checkout janus/touch-restore
# or: git apply patches/touch-restore.patch
pio run -e jc4880p4
```

Serial expect: `GT911 touch init OK`.

## Not changed
`main.cpp` UI, modes, NhShell wire, connectivity.
