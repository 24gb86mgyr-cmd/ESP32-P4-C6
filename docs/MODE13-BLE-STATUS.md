# Mode 13 BLE — implementation status (JANUS)

**Branch:** `janus/mode13-ble-stabilize`  
**Depends on:** recovered `src/main.cpp` blob `023254baceade980aa64f45ce17169c0ee021bbb` ([PR #12](https://github.com/24gb86mgyr-cmd/ESP32-P4-C6/pull/12)).

## Repository facts

| Item | Value |
| --- | --- |
| Application revision | wEXP-32 **R01.6.7** |
| Board env | `jc4880p4` |
| Framework | Arduino via pioarduino 55.03.36-1 (IDF 5.x) |
| Radio | ESP32-C6 via ESP-Hosted (SDIO); P4 has no onboard BLE |
| Host stack in app | Apache NimBLE host APIs (`nimble_port_*`, `ble_gap_*`) |

## Existing command surface (in recovered main.cpp)

| Command | Implemented |
| --- | --- |
| `init` / alias `i` | Yes — `nimble_port_init` + host task |
| `status` / `s` | Yes — initialized + ready flags |
| `scan [sec]` | Yes — passive, default 30 s, max 120 |
| `scan pulse [sec]` | Yes — active, name filter `TJ37` |
| `stop` / `e` | Yes — `ble_gap_disc_cancel` |
| `help` | Yes |
| `devices` / `list` | **No** (results only printed live) |
| `connect` / GATT | **No** (aliases reserved) |

Dispatch: `mode==13 && bleCommand(lower)`. UI remains responsive because ADV lines are queued (`bleQueue`, 32 × 512) and drained in `loop()` (up to 8 per iteration).

## Gaps / risks

1. **main tip truncated** — cannot flash current `main`.
2. No **bounded device table** for stable indices.
3. No explicit **ESP-Hosted BT setup** call in app code (relies on core defaults).
4. One-shot init; no deinit.
5. Blue-screen cause not proven — instrument with existing Serial diag lines around `nimble_port_init` before changing pool config.

## Next code steps

1. Merge PR #12.
2. Include `BleMode13.h` inventory from `bleEvent` DISC path (see header).
3. Add `devices` / `list` to `bleCommand`.
4. `pio run -e jc4880p4` + hardware acceptance in this doc’s checklist.
5. GATT only after repeated scan/stop is stable.

## Hardware acceptance checklist

- [ ] Image based on recovered R01.6.7 boots to terminal
- [ ] `m 13` then `i` → `[BLE] READY` without blue screen
- [ ] `scan 15` prints at least one advertisement; keyboard/USB still work
- [ ] `stop` then `scan 15` again succeeds
- [ ] `devices` lists bounded inventory (after inventory lands)
- [ ] (Later) connect + services on lab peripheral
