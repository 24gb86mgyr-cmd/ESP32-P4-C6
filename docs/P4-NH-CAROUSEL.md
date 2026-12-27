# P4 Night Heron carousel (JANUS)

**Baseline:** PR #12 R01.6.7 `main.cpp` blob `023254ba…`  
**Branch:** `janus/p4-nh-carousel`

## LVGL ownership

- `lvgl_glue_start(false)` — **no** service task
- **Single owner:** `loop()` → `lvgl_glue_handler()` only
- Do not enable `run_service_task=true` while also calling the handler in `loop()`

## Layers

```
board_p4_display_init / touch
        ↓
lvgl_glue (buffers, flush → present_rotated, GT911, tick)
        ↓
wEXP-32 Terminal widgets (modes 1–26)
        ↓
NhShell home carousel (TERMINAL live; others PENDING)
```

## Wire

```bash
python3 tools/wire_nh_shell.py src/main.cpp
```

Adds `#include "NhShell.h"` and `nh_shell_install(...)` after Terminal UI build. Preserves recovery baseline size (~25 KB).

## Touch acceptance (hardware)

Logical landscape after remap (`lx=py; ly=479-px`):

| Corner | Expect |
| --- | --- |
| Home / TERMINAL card | Opens wEXP Terminal |
| HOME on Terminal | Returns to carousel |
| KYBD toggle | Keyboard show/hide |
| Four corners | No axis inversion stuck |

## Flush

`board_p4_present_rotated` is **void** and blocking; `lv_disp_flush_ready` runs after return. Glue logs invalid flush args at ERROR and dimensions at DEBUG.

## Remote keyboard

Coordinate with ARGUS / BASILEUS — local touch owns the panel while session active.

## Build

```bash
pio run -e jc4880p4
```
