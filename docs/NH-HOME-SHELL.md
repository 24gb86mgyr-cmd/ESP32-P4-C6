# Night Heron Home shell (Guition P4)

Status: **contract for implementers** — wire in a follow-up PR. Does not replace R01.6.x Terminal behavior.

Coordination: Night-Heron-SENTINEL issue #6 (JANUS autonomous build-out).

## Goal

Preserve wEXP-32 Terminal as module **Terminal**. Add a Home grid so other modules can appear without rewriting the command engine.

## Non-goals

- Do not put Terminal’s log `textarea` inside `lv_tileview` horizontal swipe (scroll conflict).
- Do not delete modes, Wi-Fi STA, BLE scan, or alias/history managers.
- Do not merge Function EV / `p4-launcher` binaries into this tree.
- Do not require ADV firmware on this chip.

## Screens

| Screen | Contents |
| --- | --- |
| **Home** | Cards: TERMINAL (live), SYSTEM (Pending), NETWORK (Pending). Tap opens module. |
| **Terminal** | Existing R01.6.x UI (log, prompt, input, keyboard, mode dispatcher). |
| **Stub module** | Title + “Pending” + HOME button only. |

## API (`src/NhShell.h`)

```text
nh_shell_init()           // create Home; Terminal host container
nh_shell_show_home()      // hide module surfaces; show Home
nh_shell_open_terminal()  // show Terminal surface; focus input path
nh_shell_is_terminal()    // true while Terminal visible
```

Boot may open Terminal directly (current UX) **or** Home first; product default to decide in implementation PR. Prefer **Home first** once shell is wired so carousel is visible.

## Integration steps (implementer)

1. Keep command dispatch, `WifiStation`, managers untouched.
2. Parent existing `out` / `in` / `kb` / `prompt` / title under a `term_root` object.
3. Add Home grid on `lv_scr_act()` (or sibling full-screen obj).
4. Terminal surface gets a **HOME** control calling `nh_shell_show_home()`.
5. `pio run -e jc4880p4` must succeed with no profile file.
6. Manual check: Home → Terminal → `version` → HOME → Terminal again.

## Parity checklist (JANUS review)

- [ ] `version` / `ls` / `help` still work inside Terminal
- [ ] Wi-Fi commands still routed in modes 14/26
- [ ] No credential committed
- [ ] Stub cards do not claim live backends
- [ ] README notes Home shell when merged
