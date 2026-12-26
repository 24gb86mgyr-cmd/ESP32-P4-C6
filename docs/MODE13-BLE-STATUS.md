# Mode 13 BLE — integration (`janus/mode13-integration-v2`)

**Baseline:** recovery commit `14166b378bca8e2f51c4a235723faabf5e3b6261` (PR #12, open).

## Files

| Path | Change |
| --- | --- |
| `src/main.cpp` | Inventory in `bleEvent`/`bleCommand`; mutex; safe ADV lines |
| `src/BleMode13.h` | addr+type identity; name sanitize; drop counters; safe format |
| `tests/ble_mode13_test.cpp` | Host unit tests |

## Hosted transport

`nimble_port_init()` → host task → `ble_hs_id_infer_auto`. No app `esp_hosted_bt_*`. C6 Hosted BT image required.

## Host test

```bash
g++ -std=c++17 -Isrc -o ble_mode13_test tests/ble_mode13_test.cpp && ./ble_mode13_test
```

## Target

`pio run -e jc4880p4` (PlatformIO not present in JANUS agent environment).
