# Hosted C6 Wi-Fi association diagnosis (JANUS)

**Baseline:** `argus/p4-wifi-association-recovery` @ `709eea1`  
**Candidate branch:** `janus/wifi-assoc-evidence`  
**Constraints:** no credential changes/disclosure, no GT911, no UI rewrite, no speculative flash.

## Observed symptoms (HERON / ARGUS)

| Observation | Implication |
|-------------|-------------|
| Scan finds target AP at ~−65 dBm | RF + SDIO + C6 scan path functional |
| Credentials present in private binary | Not a missing-profile problem for that image |
| Association / IP fail | Failure is past discovery, in auth/assoc/DHCP or hosted connect sequencing |
| Disconnect reasons **201, 205, 1** | See taxonomy below |

## Disconnect reason taxonomy (ESP-IDF)

| Code | Name | Typical meaning |
|-----:|------|-----------------|
| **1** | UNSPECIFIED | Internal failure, OOM, or remote unspecified |
| **201** | NO_AP_FOUND | Target BSS not selected at connect time; **or** open/PSK mismatch historically mapped here; **or** low RSSI / wrong band |
| **205** | CONNECTION_FAIL | Generic connection failure (hosted opaque mapping common) |
| 15 / 204 | HANDSHAKE_TIMEOUT | Often wrong PSK (do not log secrets) |
| 202 | AUTH_FAIL | Auth rejected |

Scan success + 201 on connect strongly suggests **connect-time BSS selection / security filter / stale STA state**, not a dead radio.

## Prior recovery (`709eea1`) — what it already does

- `STA.begin` + explicit disconnect settle
- `setSleep(false)`
- Pre-connect passive scan → directed BSSID/channel connect, then undirected
- WPA2+ min security
- Private embedded profile precedence over NVS when valid
- Longer timeout (22 s)

That is **strategy**, not a blind reconnect storm. Residual failures need **evidence**, not more loops.

## This candidate adds

1. **Structured evidence** (no SSID/password): scan hits, best RSSI, channel, BSSID found, directed?, protocol limited?, seen auth mask, chosen auth mode, reason guide text.
2. **Best-effort `setProtocol(STA, 11B|11G|11N)`** — avoid 11ax HE association path known to stress P4+C6 hosted links.
3. **Settle delays** after disconnect/scan before auth.
4. **Still at most two strategies** (directed then undirected) — not N retries.

## Mode 13 BLE (independent validation)

On recovery-tip `main.cpp`:

- `m 13` → BLE mode; `i` / `init` → `nimble_port_init()` with serial diag timestamps
- Scan via `ble_gap_disc`; cancel on exit/mode change
- Status reports `bleStarted` / `bleReady`

**Acceptance path (hardware):** `m 13` → `init` → wait READY → `scan 15` → `stop` / `e`. UI and touch must remain responsive.

## What HERON should capture once (minimal burden)

After ARGUS builds this candidate and quorum agrees:

```
m 14
diag
c
diag
```

Paste **only** the `[Wi-Fi] Events…` / reason / auth-mask lines (no profile dump with secrets).

Interpret:

- `hits=0` → SSID string mismatch vs scan names (encoding/space), not radio death  
- `hits>0` + `OPEN` in auth mask + PSK connect → 201-class security mismatch  
- `directed=yes` + 205 → AP/hosted reject after directed join — check AP MAC filter / WPA3-only / captive  
- `proto=BGN` still fails → escalate C6 **slave firmware revision** vs host stack  

## C6 firmware / SDIO (escalate, do not guess-flash)

If evidence shows directed BSSID path fails with 1/205 despite strong RSSI:

1. Confirm C6 runs matching **esp_hosted slave** image for the host stack (pioarduino 55.03.36-1 / arduino-esp32 3.x).  
2. Guition pins: SDIO CLK18 CMD19 D0–D3 = 14–17 (`board_p4_pins.h`).  
3. Do **not** reflash C6 without a known-good image SHA and Broderick authority.

## Out of scope here

- `src/nh_port/`  
- Credential files / values  
- GT911 / display  
- Merge/flash without quorum  
