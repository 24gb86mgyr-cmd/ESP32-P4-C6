# Night Heron ADV ↔ ESP32-P4 Capability Parity Analysis
**Date:** 2026-12-30  
**ADV baseline:** Night-Heron @ `9a5eb04ed764c800f60cdbfedcfb1c9c8dbfacbf` (PHOSPHOR / CLI4)  
**P4 baseline:** ESP32-P4-C6 @ `0deae4b0d618f8b51890f7bd60abcf7b069e7d1d` (WEXP-32 R01.6.7 + nh_port)  
**Status:** Investigation complete; implementation and regression in progress  

## Classification Key
- **Implemented**: Command/mode present and functional on P4 (verified by source inspection or existing host tests).
- **Partial**: Core logic present but missing hardware binding, full argument handling, or UI integration.
- **Missing**: No equivalent on P4.
- **Hardware-inapplicable**: ADV-specific peripheral (Grove NFC, SX1262, etc.) with no P4 equivalent; must remain external/backend.
- **Reuse candidate**: ADV code that can be imported with minimal adaptation.

## Radio capability correction
- C6 (onboard coprocessor): 2.4 GHz Wi-Fi and BLE.
- C5 (external bridge): dual-band 2.4/5 GHz diagnostics.

## Command-by-Command Comparison (selected high-priority)

| ADV Command | Alias | P4 Status | Notes / Reuse |
|-------------|----------------|----------|---------------|
| HELP / DICT / ALIASES | H / D / A | Implemented | Local `dict`/`alias` plus `NH HELP`, `NH DICT [text]`, `NH ALIASES` in `NhCore::execute` (NH short forms only; user shortcuts stay with local `alias`). |
| SYSTEM / INFO / MEMORY / UPTIME / POWER | SYS / I / MEM / UP / PWR | Implemented | NhCore::execute; PSRAM and CPU metrics exposed. |
| HEALTH / SELFTEST / CHRONOS | HL / ST / CH | Implemented | Passive snapshot; no bus/RF probe. |
| NETINFO / CONNECT / STATUS | NET / C / S | Implemented | Mode 14/26 via WifiStation; NH NETINFO overlays C5 freshness. |
| CAPS / MODULES | CAP | Implemented | NhCore capabilities[] registry. |
| LAB EVIDENCE STATUS / SNAPSHOT / PAGE / EXPORT | LES / LEF / LEP | Implemented | EdgeEvidence.h reused; host tests exist. Bare `NH LEP` / `NH EVIDENCE PAGE` returns a page-usage error. |
| C5 PING / STATUS / RESULT / CANCEL / TARGET / LINK | WP / WS / WR / WC | Partial | Framed TCP worker; authenticated NEXUS preferred when READY. |
| 4CAST / 4C | 4C | Partial | FourCastClient + 4C2 parser reused; explicit private NEXUS host. |
| MESH CAPS / STATUS / ZB DEVICES / TH NEIGHBORS | — | Partial | Allowlist + queue path; C5 image capability not guaranteed. |
| NFC SCAN / STATUS / NDEF / PROBE | NS / NR / ND / NP | Hardware-inapplicable | No ST25R3916 on P4. |
| LORA INIT / RX / STATUS / PACKET / TX | LI / LR / LT / LP / LTX | Hardware-inapplicable | No SX1262; MeshCore requires remote radio service. |
| GPS START / STATUS / STOP | GS / GT / GX | Hardware-inapplicable | No GNSS receiver on base P4. |
| BLE SCAN / STATUS / CANCEL | BS / BT / BC | Partial | Mode 13 hosted NimBLE on C6; NEXUS ownership evolving. |
| SURVEY START / STATUS / PAGE / CANCEL | SVR / SVS / SVP / SVC | Missing | Merged S3+C5 survey not yet ported. |
| FIELD STATUS / CANCEL | FS / FC | Missing | Field session lifecycle not present. |
| WEB STATUS | WEB | Missing | On-device web console not ported. |
| ZT / ZT STATUS / ZT DO | — | Partial | Mesh inventory path present; signed mutation excluded. |
| DISPLAY STATUS | DS | Partial | LVGL/MIPI path exists; PHOSPHOR NEON geometry not yet matched. |
| MODE / EXIT / LS | M / QUIT | Implemented | Existing 26-mode table (shared `NHShared::modeNames`). `NH MODE [n\|name]` selects through a shell hook; modes without a P4 backend answer `UNSUPPORTED`. |

## Mode-by-Mode Comparison

| Mode | ADV Behavior | P4 Status | Notes |
|------|--------------|-----------|-------|
| 1 HIZ / Terminal | Full CLI4 + dictionary | Implemented | Preserved; NH commands additive. |
| 12 USB | Console diagnostics | Implemented | Native USB serial. |
| 13 BLE | Local scan + status | Partial | Hosted on C6; NEXUS integration active. |
| 14 WIFI | Station + survey | Implemented | Existing WifiStation; survey merge missing. |
| 26 WEXP | C5 bridge | Partial | Framed requests + NEXUS fallback; authenticated pairing preserved. |
| 2–11, 15–25 | Various bus/radio | Hardware-inapplicable / Pending | No local drivers; expander/backend path open. |

## Reuse Inventory (prioritized)

| ADV Component | Location | P4 Status | Action |
|---------------|----------|-----------|--------|
| EdgeEvidence journal | firmware/R03.0/src/EdgeEvidence.h | Reused (copied) | Keep; extend metrics for PSRAM/PPA. |
| C5Frame parser | (referenced) | Reused | Already in nh_port. |
| FourCast2 / Client | — | Reused | Host-tested. |
| CommandDictionary | firmware/R03.0/src/CommandDictionary.h | Not shared | Extract normalize/expand for dual use. |
| Evidence sampling flags | — | Partial | Map P4-specific (PSRAM free, DSI status). |

## P4-Specific Optimization Opportunities
- **PSRAM**: 16/32 MB in-package; use for large evidence rings, framebuffers, and survey caches.
- **Display**: MIPI DSI (2-lane 1.5 Gbps) + PPA for rotation/scale/alpha.
- **Dual-core**: Offload C5 worker and evidence sampling to second core; keep LVGL on primary.
- **C6 coprocessor**: Hosted 2.4 GHz Wi-Fi/BLE already working.
- **C5**: Dual-band 2.4/5 GHz diagnostics.

## Regression & Blockers
- Host tests: `nh_port_test`, `nh_fourcast2_test`, `nh_nexus_frame_test` exist and pass on target.
- Target build: PlatformIO `jc4880p4` previously reported PASS (app ~1.3 MB, RAM 21%).
- Outstanding: Full CLI4 contract parity for SURVEY/FIELD/WEB; PHOSPHOR NEON exact geometry preservation; authenticated wireless pairing must not be disturbed.
- Hardware: NFC/LoRa/GNSS remain external; no local driver assumptions.
- Source-inspected vs hardware-verified: all classifications above are source-inspected unless noted as prior host-test or prior build PASS.

## Next Implementation Actions
1. Shared dictionary header (non-conflicting).
2. SURVEY merge path using existing C5 allowlist (where hardware permits).
3. PSRAM-aware evidence extension.
4. Draft branch with isolated patches + host regression harness.
5. Report exact SHAs and build logs to CHANNEL 6.
