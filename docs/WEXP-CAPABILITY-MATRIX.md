# WEXP capability baseline

This inventory describes PR [#11](https://github.com/24gb86mgyr-cmd/ESP32-P4-C6/pull/11)
at `47d00748697cb0730922e5ee23cd0b3146867314`, including its restored
R01.6.7 terminal and Home integration. It is not a claim about a different
installed image. No firmware behavior is changed by this document.

**Classification:** implemented / hardware-unverified means the described
scope exists in source, not that every feature implied by a mode name exists.
Remote-dependent is an additional dependency, not proof of a functioning
transport. Partial means only the stated subset is present. Placeholder means
no mode-specific protocol handler is integrated. Hardware-verified requires
explicit evidence of an actual device test of the relevant capability and
revision. No complete WEXP mode below meets that bar in the available evidence.
The [vendored BSP notes](../vendor/guition-bsp/README.md) report real-hardware
board bring-up and Wi-Fi observations, but do not test this WEXP revision or
establish that its terminal, Home, or radio commands work on a device.

The authoritative registration and dispatcher are
[`modes`, `modeInfo`, `modeNumber`, and `execute`](../src/main.cpp).
Every mode can use common console commands; that does not implement its named
protocol. An unhandled command falls through to `UNAVAILABLE`, while `scan`
and `ble` can instead print navigation guidance.

## Registered modes

| # | Mode | Baseline capability and dependency | Classification / evidence |
|---|---|---|---|
| 1 | HIZ | P4 Home-console navigation and shared commands; not a demonstrated electrical high-impedance pin mode. | Partial; hardware-unverified. `execute`, `modeInfo` in [main.cpp](../src/main.cpp). |
| 2 | 1WIRE | No 1-Wire operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 3 | UART | No general-purpose UART mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 4 | HDUART | No half-duplex UART mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 5 | I2C | No user I2C mode operations; board touch-driver I2C is separate. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 6 | SPI | No SPI mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 7 | 2WIRE | No 2-wire mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 8 | 3WIRE | No 3-wire mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 9 | DIO | No digital I/O mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 10 | LED | No LED mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 11 | INFRARED | No infrared mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 12 | USB | P4 USB serial console, local ping and status; not a general USB protocol tool. | Partial; hardware-unverified. `execute`, `setup`, `loop` in [main.cpp](../src/main.cpp); USB flags in [platformio.ini](../platformio.ini). |
| 13 | BLUETOOTH | Hosted C6 NimBLE initialization, status, passive scan, active TJ37-name scan and stop; no pairing, connection or GATT commands. | Partial and C6/transport-dependent; hardware-unverified. `bleCommand`, `bleEvent`, `execute` in [main.cpp](../src/main.cpp). |
| 14 | WIFI | Hosted C6 station profile setup, passive scan/list, connect/disconnect and diagnostics. | Implemented for stated STA scope, C6/transport-dependent, hardware-unverified. `execute` in [main.cpp](../src/main.cpp); `wifiStationCommand`, `scanTask`, `wifiTask` in [WifiStation.cpp](../src/WifiStation.cpp). |
| 15 | JTAG | No JTAG mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 16 | I2S | No user I2S mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 17 | CAN | No CAN mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 18 | ETHERNET | No Ethernet mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 19 | SUBGHZ | No Sub-GHz mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 20 | RFID | No RFID mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 21 | RF24 | No RF24 mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 22 | FM | No FM mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 23 | CELL | No cellular mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 24 | LORA | No LoRa mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 25 | EXPANDER | No expander transport or mode operations. | Placeholder; dispatcher fallback in [main.cpp](../src/main.cpp). |
| 26 | WEXP | Shared local system status and mode-14 station commands; status reports C5 TCP and Pi SSH as pending. | Partial and C6/transport-dependent for station operations; hardware-unverified. `execute` in [main.cpp](../src/main.cpp); [WifiStation.cpp](../src/WifiStation.cpp). |

## Supporting capabilities

| Capability | Baseline and evidence | Status / limits |
|---|---|---|
| Terminal and mode navigation | `execute`, `menu`, `helpPage`, alias/history managers, `setup` and `loop` in [main.cpp](../src/main.cpp); [Managers](../src/Managers). | P4-local implementation, hardware-unverified. Common `ping` is local, not a network reachability test. USB processing depends on successful display/LVGL initialization; there is no serial-only recovery path. |
| Home / Terminal switching | `nh_shell_install`, `nh_shell_show_home`, `nh_shell_open_terminal` in [NhShell.cpp](../src/NhShell.cpp); [host test](../tests/nh_shell.cpp) checks 1,000 transitions, widget/timer counts, input, cursor and keyboard visibility. | P4-local implementation, hardware-unverified. The host test substitutes layout handling and does not run firmware history, FreeRTOS or radio tasks. SYSTEM and NETWORK cards are disabled placeholders. |
| Panel display and touch | `board_p4_display_init`, `lvgl_glue_start` in [main.cpp](../src/main.cpp); [lvgl_glue.c](../src/lvgl_glue.c) and [board_p4.c](../vendor/guition-bsp/src/board_p4.c). | P4-local integration, hardware-unverified for this baseline; vendor board-level hardware evidence is not a test of this image. |
| Wi-Fi scan and list | `scanTask`, `wifiStationUpdate`, `networkPage` in [WifiStation.cpp](../src/WifiStation.cpp); [NetworkList.h](../src/NetworkList.h) and [host test](../tests/network_list.cpp). | C6-dependent, hardware-unverified. Passive scan considers at most 256 driver entries; list test covers deduplication, sorting and pagination, not radio results. |
| Wi-Fi profile and connection | `profileKey`, `execute` in [main.cpp](../src/main.cpp); `wifiLoadProfile`, `manageProfile`, `connectStation`, `stationEvent` in [WifiStation.cpp](../src/WifiStation.cpp). | P4 profile/NVS plus C6 station transport; hardware-unverified. Setup is touchscreen-only, save requires a connected profile with IP, and NVS encryption is not enabled. During entry, non-Ctrl+C USB input is discarded and radio updates deferred. A compatible hosted C6 image is required. |
| Wi-Fi diagnostics | `stationEvent`, `evidence`, `wifiStationStatus`, `wifiStationCommand` in [WifiStation.cpp](../src/WifiStation.cpp); [checker](../tools/check_p4.py) and [simulated response tests](../tools/test_check_p4.py). | Implemented, hardware-unverified. Diagnostics show observations, not independent proof of C6 firmware or authentication. Checker tests do not exercise a device. |
| BLE and PULSE | `bleCommand`, `bleEvent` in [main.cpp](../src/main.cpp). | C6-dependent, hardware-unverified. TJ37 is an exact-name discovery filter, not watch pairing; GATT and subscriptions are not integrated. |
| C5 TCP / Pi SSH | Explicitly reported pending by `execute` in [main.cpp](../src/main.cpp). | Unsupported in the WEXP dispatcher; no operational remote backends evidenced. |
| P4 control server | [P4Control.h](../src/P4Control.h) contains a server and references `nh_p4_open_module` and `UplinkLocal.example.h`, but is not included or started by the baseline firmware. | Isolated, incomplete integration; not evidence of an accessible server. |
| Night Heron status adapter | [component README](../components/nh_status/README.md), [adapter](../components/nh_status/status_adapter.cpp), [fixture test](../tests/nh_status/status_adapter_test.cpp). | Host-tested isolated parser only; no MQTT transport or firmware UI wiring. Not a live status capability. |

## Open evidence and implementation gaps

- Obtain a successful target build and device observations for this exact
  revision: display/touch, USB, Home/Terminal transitions and input/history,
  C6 readiness, BLE scans, and Wi-Fi scan/connect/disconnect/profile storage.
  PR #11 reports its target build blocked by dependency-download TLS errors;
  its host checks do not substitute for a device test.
- Resolve observed association failures with device-specific evidence; no
  root cause or successful association for this revision is established here.
- Modes 2–11 and 15–25 need actual handlers and suitable hardware, pin and
  transport integration before their names imply protocol support. BLE pairing
  and GATT, C5 TCP, Pi SSH, and Home SYSTEM/NETWORK are separate missing scopes.
- JANUS reviewed PR #11 and was asked on [#6](https://github.com/24gb86mgyr-cmd/ESP32-P4-C6/pull/6)
  for device observations; no device report was present in that thread when
  this baseline was recorded. Do not promote a capability to hardware-verified
  without a specific test and revision.
