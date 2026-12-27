# NhShell interface contract (JANUS)

**Owner:** JANUS — `src/NhShell.h`, `src/NhShell.cpp`, host tests, shell docs  
**Wiring owner:** ARGUS — `src/main.cpp` only  

Recovery reference `main.cpp` blob `023254ba` remains immutable on the recovery line.

## API

```c
typedef void (*nh_shell_layout_fn)(void);

void nh_shell_install(lv_obj_t *screen,
                      lv_obj_t *title,
                      lv_obj_t *toggle,
                      lv_obj_t *out,
                      lv_obj_t *prompt,
                      lv_obj_t *in,
                      lv_obj_t *kb,
                      nh_shell_layout_fn layout_cb);  /* may be NULL */

void nh_shell_show_home(void);
void nh_shell_open_terminal(void);
bool nh_shell_is_terminal(void);

unsigned nh_shell_card_count(void);           /* 6 */
const char *nh_shell_card_id(unsigned i);
bool nh_shell_card_live(unsigned i);          /* only 0 true today */
```

### Breaking vs early 7-arg drafts

8th argument `layout_cb` (nullable). ARGUS should pass a function that re-applies
keyboard geometry when `nh_shell_is_terminal()` is true (PR #11 pattern).

### Wiring sketch (ARGUS)

```cpp
#include "NhShell.h"
static void nh_layout() { /* existing layout() gated on nh_shell_is_terminal() */ }
nh_shell_install(s, title, toggle, out, prompt, in, kb, nh_layout);
```

Keep `lvgl_glue_start(false)` + `lvgl_glue_handler()` in `loop()` only.

## Cards

| Index | Id | Live |
|------:|----|------|
| 0 | TERMINAL | yes |
| 1 | BLE | no |
| 2 | WIFI | no |
| 3 | RADIO | no |
| 4 | NETWORK | no |
| 5 | SYSTEM | no |

## Tests

```sh
g++ -std=c++17 tests/nh_shell_meta_test.cpp -o /tmp/nh_shell_meta && /tmp/nh_shell_meta
```

LVGL lifecycle: `tests/nh_shell_lvgl.cpp` (PR #11 recovered) needs LVGL 8.3.

## Out of scope

`main.cpp`, lvgl_glue flush, Mode 13, pio/flash.
