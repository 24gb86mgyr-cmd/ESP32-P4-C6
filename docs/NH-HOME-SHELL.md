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
- No `lv_tileview` over the log (avoids scroll fights).

## Files

- `src/NhShell.h` / `src/NhShell.cpp` — shell
- `src/main.cpp` — calls `nh_shell_install(...)` after LVGL terminal widgets are built

## Build

```sh
pio run -e jc4880p4
```

No credentials required. Manual: Home → TERMINAL → `version` → HOME.
