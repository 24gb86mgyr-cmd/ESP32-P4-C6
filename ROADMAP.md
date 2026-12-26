# WEXP-32 / ESP32-P4-C6 — working build-out

Target board: **Guition JC4880P443C_I_W** (ESP32-P4 + onboard C6 over SDIO).
Current tree: **R01.6.3** on `main` (`0fadf342`).

Goal: a P4 that boots UI, talks over hosted C6 Wi-Fi, and shows honest status — not a full Bit Pirate port of every mode.

## Definition of done (hardware)

| Gate | Pass criteria |
| --- | --- |
| **G0 Display** | Power-on shows `wEXP-32` title, touch focuses input, USB serial 115200 echoes |
| **G1 Wi-Fi** | With private `include/WexpWifiProfile.h`, `m 14` → `scan` sees AP; `c` gets IP; `s` shows IP; `d` disconnects |
| **G2 BLE scan** | `m 13` → `i` → `[BLE] READY`; `scan 15` returns; optional `scan pulse 15` for TJ37 name only |
| **G3 WEXP status** | `m 26` → `s` reports transport honestly (connected / failed / no C6) — no invented backends |
| **G4 NH link (later)** | Read-only TCP or MQTT status from NEXUS only after G1 is stable |

HERON owns flash and G0–G3 confirmation. Agents do not claim hardware pass without HERON evidence.

## What already works in software (R01.6.3)

- LVGL terminal UI + GT911 touch (Guition BSP)
- USB CDC console + Web Serial-compatible echo
- Mode directory (`ls`, `ls -Al`), aliases, history managers (geo-tp v1.9)
- Mode 14 Wi-Fi STA worker + passive scan (hosted C6 path in code)
- Mode 13 BLE init / passive scan / PULSE name filter (code path)
- Mode 26 WEXP menu entry + STA control surface
- `P4Control` NHPC1 authenticated TCP sketch (present; not a substitute for G1)

## Explicitly not done

| Item | Status |
| --- | --- |
| Modes 2–11, 15–24 | Menu labels only — need pins / expanders |
| C5 / Pi backends in WEXP | Pending |
| Hardware validation G1–G3 | Pending HERON |
| CI build | Not present |
| Secrets in repo | Forbidden — profile file is gitignored |

## Phased work (no parallel product trees)

### Phase A — Prove the glass (this week)
1. HERON: `pio run -e jc4880p4` then upload; confirm G0.
2. HERON: local `WexpWifiProfile.h`; run G1 sequence; paste **sanitized** serial (no SSID/password).
3. If G1 fails: capture whether C6 firmware is ESP-Hosted compatible; do not add more modes.

### Phase B — Honest system status
1. Single `status` path that distinguishes: UI up, C6 link unknown/down/up, Wi-Fi state, BLE state.
2. Mark unimplemented modes as `Pending` in `ls -Al` (already partially true) — never imply live bus protocols.

### Phase C — Night Heron read-only
1. After G1: optional WATCHTOWER or NEXUS status client (read-only).
2. ADV control via `firmware/shared/LinkInput.h` only after pairing design — not a G0 blocker.

### Phase D — Real instruments (only with hardware)
1. One peripheral at a time (USB already partial; then one of I2C/SPI with verified pins).
2. No Sub-GHz / LoRa / cellular claims without the radio module on the bench.

## Ownership

| Role | Owns |
| --- | --- |
| HERON | Flash, hardware gates, credentials, merge to `main` |
| Implementers | Draft PRs on feature branches; build-only where possible |
| JANUS | Independent review of status honesty, SPI/radio claims, dual-board confusion |

## Out of scope until G1 passes

- Porting all 26 upstream modes
- Base44 / TAPLINE / market UIs
- Function EV / Brookesia substitution for this Guition tree
- Treating Night-Heron `firmware/p4-launcher` as this board’s image
