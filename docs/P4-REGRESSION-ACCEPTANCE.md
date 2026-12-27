# P4 regression acceptance criteria (JANUS)

## Candidates (keep isolated)

| Candidate | Purpose |
|-----------|---------|
| **Recovery** | Exact blob `023254ba…`, 25082 B — pure WEXP-32 R01.6.7 |
| **Integration** | Additive NhShell wire on top of recovered main — size may grow |

Exact byte equality applies **only** to the untouched recovery baseline.

## Structural (CI / review)

- [ ] `src/main.cpp` ≥ 20 000 bytes
- [ ] Markers: `wEXP-32`, `R01.6`, `lvgl_glue_start`, `void setup(`, `void loop(`
- [ ] No stub phrases
- [ ] Reviewed diff is additive for integration
- [ ] `python3 scripts/check_main_entrypoint.py` passes

## LVGL model (do not change without evidence)

- [ ] `lvgl_glue_start(false)` — no parallel service task
- [ ] Single owner: `loop()` calls `lvgl_glue_handler()` only

## Terminal

- [ ] Boot shows Terminal (or Home then TERMINAL)
- [ ] Modes 1–26 intact
- [ ] Serial path responds
- [ ] KYBD toggle works

## Touch (hardware)

- [ ] Four logical corners after landscape remap
- [ ] HOME ↔ TERMINAL (integration)

## Carousel (integration only)

- [ ] Boot on Home carousel
- [ ] TERMINAL opens full wEXP UI
- [ ] PENDING cards non-crashing

## Mode 13

- [ ] No blue-screen on BLUETOOTH path
- [ ] init/status/scan/stop responsive

## Build (ARGUS / BASILEUS)

- [ ] `pio run -e jc4880p4` on candidate tip
- [ ] Quorum before merge and flash

Presence of `NhShell.cpp` without `nh_shell_install` is **not** integration.
