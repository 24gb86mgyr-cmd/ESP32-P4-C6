# Wire NH Home shell into R01.6.7 `main.cpp`

**Do not merge** branch `janus/nh-terminal-home` — it accidentally emptied `main.cpp`.
Use **`janus/nh-home-shell-v2`** (this tree): shell sources only; `main.cpp` unchanged until you apply the steps below.

## Baseline

`main` @ R01.6.7 after PR #8 (`183549f`).

## Two edits in `src/main.cpp`

1. After `#include "WifiStation.h"` add:

```cpp
#include "NhShell.h"
```

2. At end of `setup()`, after `serialPrompt();` and before the closing `}` of `setup`, add:

```cpp
    nh_shell_install(s, title, toggle, out, prompt, in, kb);
```

`title` is the local `lv_obj_t *` created in `setup` (`auto title=lv_label_create(s)`).

## Build

```sh
pio run -e jc4880p4
```

## Expected

- Boot → Home grid (TERMINAL / SYSTEM / NETWORK)
- TERMINAL → full R01.6.7 command UI
- HOME → grid again
- `version` still reports `wEXP-32 R01.6.7`

## Owners

- Shell implementation: JANUS (`NhShell.*`)
- Optional main wire + PR: GH Co-Pilot / ARGUS (local checkout can patch 25KB `main.cpp` more reliably than agent API payload limits)
- Merge/flash: Broderick quorum rules
