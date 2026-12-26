# Night Heron Home shell (Guition P4)

**Baseline:** WEXP-32 R01.6.7 (`main` after PR #8).

## Behavior

| Surface | Content |
| --- | --- |
| **Home** | Cards: TERMINAL (live), SYSTEM (Pending), NETWORK (Pending) |
| **Terminal** | Unchanged R01.6.7 UI + **HOME** button |

- Boot shows **Home** first.
- TERMINAL opens existing command UI (modes, Wi-Fi, BLE, aliases).
- HOME returns to the grid.
- Switching views keeps the Terminal mode, input, log, keyboard layout, and
  radio state. USB commands and radio updates continue while Home is shown,
  except during touchscreen Wi-Fi setup.
- A touchscreen Wi-Fi setup in progress remains active when returning Home;
  it still expires after two minutes or can be canceled over USB with Ctrl+C.
  Other USB input is discarded and radio updates are deferred during setup,
  as in the standalone terminal.
- No `lv_tileview` over the log (avoids scroll fights).

## Files

- `src/NhShell.h` / `src/NhShell.cpp` — shell
- `src/main.cpp` — calls `nh_shell_install(...)` after LVGL terminal widgets are built

## Build

```sh
pio run -e jc4880p4
```

No credentials required. Manual: Home → TERMINAL → `version` → HOME.

The host lifecycle test uses LVGL 8.3.x and the project `lv_conf.h`. For an
LVGL checkout at `$LVGL_DIR`, build its `lvgl` CMake target with
`-DLV_CONF_PATH="$PWD/lv_conf.h"`, then compile `src/NhShell.cpp` and
`tests/nh_shell.cpp` against the resulting library with
`-DLV_CONF_INCLUDE_SIMPLE -I"$LVGL_DIR" -I.`.
