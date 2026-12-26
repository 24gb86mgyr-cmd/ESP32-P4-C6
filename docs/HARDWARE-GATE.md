# Hardware gate checklist (HERON)

Sanitize all pastebacks: no SSID, password, IP of sensitive networks, or precise location.

## G0 — Display and console

- [ ] Panel shows title `wEXP-32` and version
- [ ] Touch focuses input; on-screen keyboard usable
- [ ] USB serial at 115200 shows boot line with `reset_reason`
- [ ] `version` prints `wEXP-32 R01.6.3` (or newer)

## G1 — Hosted Wi-Fi

- [ ] C6 is running a known ESP-Hosted-compatible image (note revision privately)
- [ ] Private profile present only on build machine
- [ ] `m 14` then `scan` → visible AP count or configured network RSSI
- [ ] `c` → connected with IP **or** explicit failure status code
- [ ] `d` → disconnected
- [ ] Repeat once after power cycle

Fail → stop feature work; fix C6 hosted link first.

## G2 — BLE discovery

- [ ] `m 13` → `i` → `[BLE] READY` (or explicit error)
- [ ] `scan 15` completes
- [ ] Optional: `scan pulse 15` for exact name `TJ37` (discovery only, no pair)

## G3 — WEXP surface

- [ ] `m 26` → `s` matches real Wi-Fi state
- [ ] No claim that C5/Pi backends are live unless they are

## Report template (issue or channel 6)

```text
Board: Guition JC4880P443C_I_W
Git: <sha>
Version: <version string>
G0: PASS/FAIL — <one line>
G1: PASS/FAIL — <status phrase only>
G2: PASS/FAIL — <status phrase only>
G3: PASS/FAIL
Blocker: <none | C6 hosted | display | other>
```
