# ADV → P4 portability wave 1 — ARGUS

**Scope**: extend the existing WEXP-32 Terminal with usable Night Heron
instruments without replacing the Home visual layout, touch driver, Wi-Fi
profile or existing Mode 13 implementation. Includes functional panels for
all five previously non-clickable Home cards. JANUS retains his separate lane. No merge, flash or remote
radio mutation is authorized by this work.

## Provenance and integration

- P4 parent: `35dc5cd9c0e22b797968674fcdbb03a7cab1efb1`
  (`argus/p4-phosphor-ui`, merged PR #23); Home UI is the PR #22 design.
  Entrypoint blob `c560a382f6750c434f7dbff40f4a167962cccc37`;
  Home shell blob `e9d5a8b35d9608de84cae9b609997474cad189a5`.
- ADV source: Night-Heron `c0f007e04794ce8e7069b04572a85225708aabc7`
  (`firmware/R03.0/src`). EdgeEvidence, the C5 frame parser,
  FourCast2 and FourCastClient are reused rather than rewritten.
  The Night-Heron MIT license is included. The 4C2 regression fixture
  has a synthetic location and an adjusted include.
- The `tools/wire_nh_features.py` script applies exact minimal dispatch
  hooks in both main and Home shell, refusing incomplete, ambiguous or
  changed anchors. It changes only status labels and callback wiring on
  the existing Home; no dimensions, positions, icons or palette changed.
  The wired entrypoint is 25,662 bytes, blob
  `7674ba3bd2563f0b7c255fab5904a67e324356f2`.
- The candidate includes these hooks in its isolated branch; the script
  is idempotent and tests prove reversing each exact hook restores the
  pinned source. Build from a clean review worktree:

```sh
python3 tools/wire_nh_features.py --check
python3 scripts/check_main_entrypoint.py
git diff --check
pio run -e jc4880p4
```

Never apply this to a detached or different device without first
reviewing the diff and confirming the correct P4 target. No upload command
is included.

## Capability delivery

| ADV feature | P4 implementation | Status |
|---|---|---|
| Terminal, aliases, dictionary, USB | Existing WEXP-32; NH HELP/CAPS | Preserved, new commands wired |
| Home navigation | BLE, WIFI, RADIO, NETWORK, SYSTEM panels use existing dispatcher | Click routes compiled; hardware unverified |
| System, memory, uptime, Chronos | Local P4 metrics; no ADC mock | Target compiled |
| Health, passive self-test, power | Observed reset/heap/link and explicit N/A where no sensor qualified | Target compiled |
| Edge evidence | 64-entry volatile ring, ADV EV schema, generation-tagged frozen pages (8 rows) | Host tested / target compiled |
| WEXP / SENTINEL | Explicit read-only C5 requests, private configured target, correlated BEGIN/END, bounded worker | Parser host tested / target compiled |
| Zigbee / Thread | C5 CAPS, STATUS and bounded inventory commands; no job/mutation forwarding | Target compiled / remote capability unknown |
| 4CAST | Original nonblocking ADV client + verified 4C2 record parser; explicit private NEXUS host | Parser host tested / target compiled |
| NETWORK | Existing Wi-Fi station status + NH NETINFO | Preserved |
| BLE | Existing Mode 13 | JANUS lane; no claim of runtime fix |
| NFC, LoRa, GNSS, MeshCore | External backend needed; no local driver/board assumptions | Pending |
| Settings / archive / complete Lab | Existing controls; RAM export over USB; persistent storage/settings and full CLI4 compatibility not claimed | Partial |
| NEXUS WATCHTOWER, Pi SSH, ATHENA/HERMES | Existing status adapter is separate; authenticated transport/session routing outstanding | Pending |

## Console walk-through (USB or existing Terminal)

Local:
```text
NH HELP
NH CAPS
NH SYSTEM
NH MEMORY
NH CHRONOS
NH HEALTH
NH POWER
NH NETINFO
LAB EVIDENCE STATUS
LAB EVIDENCE SNAPSHOT
LAB EVIDENCE PAGE 1
```

C5, after connecting Wi-Fi in existing Mode 14:
```text
NH C5 TARGET <your private C5 IPv4>
NH C5 PING
NH C5 RESULT
NH C5 LINK
NH C5 STATUS
NH C5 RESULT
NH MESH CAPS
NH C5 RESULT
NH MESH ZB DEVICES
NH C5 RESULT
```
Only one explicit request at a time. The target is volatile, no IP or
credentials are compiled in. Framed PING measures an unauthenticated
observation, not trustworthy identity. UNKNOWN/OFFLINE is not a failure
of the P4 port by itself. Remote C5 capability and allowlist policies
still apply. No automatic radio initialization or network join.
Remote RF scans, signed mutations, arbitrary commands and RF changes
are deliberately excluded. A BLE scan or station disconnect cancels the
pending request at the next foreground telemetry poll. Cancellation
is cooperative; socket connect/write can take time in the worker.
Only complete frames are displayed; capped output is flagged PARTIAL.

4CAST via NEXUS (same read-only HTTP service on private LAN as ADV):
```text
NH 4CAST HOST <your private NEXUS IPv4>
NH 4CAST <five-digit ZIP> F
NH 4CAST STATUS
NH 4CAST CANCEL
```
No automatic location/default ZIP, no stored host and no external direct
weather call. Gateway access policy may need to allow P4 independently
of ADV. This path is LAN HTTP, not authenticated TLS, so use only on the
trusted lab LAN. Cached records explicitly disclose age and stale status.
The alternate legacy `NH C5 4CAST <ZIP>` forwards the original read-only
bridge verb but depends on C5 image support.

## Verification checklist for hardware

1. HERON confirms Terminal touch works; do not change the GT911 driver
   on that evidence. Reconcile JANUS independently and build the exact
   combined candidate before asking for flash quorum.
2. Compare boot screen, terminal, keyboard, Wi-Fi/connectivity and
   terminal USB behavior with the existing successful baseline.
3. Tap all six Home cards, exercise Home/Terminal returns and each
   panel control; prove Mode 13 behavior separately.
4. Confirm local NH commands and EV snapshot/page output. Disconnect
   Wi-Fi and verify it remains responsive while a C5 request is pending.
5. With the intended C5 and NEXUS endpoints explicitly configured,
   verify framed PING, STATUS, appropriate mesh profile, real forecast,
   cancellation, connection down/up and repeated operation.
6. Record exact combined commit and SHA-256. No firmware release claims
   until board acceptance. Existing recovery image remains unchanged.

## Native checks

```sh
g++ -std=c++14 -Wall -Wextra -Werror -Isrc tests/nh_port_test.cpp -o /tmp/nh-port-test
/tmp/nh-port-test
g++ -std=c++14 -Wall -Wextra -Werror -Isrc tests/nh_fourcast2_test.cpp -o /tmp/nh-4cast-test
/tmp/nh-4cast-test
python3 tests/test_nh_wire.py
```
The host suite covers the actual evidence ring and frozen snapshots,
strict command/target allowlists, malformed/truncated C5 framing,
the reused 4C2 decoder and the additive integration guard. The Home shell
label OPEN means a panel is openable, not that an external peripheral is
qualified. The existing nh_shell_card_live metadata keeps its historic
hardware-ready semantics; the new dispatch does not rely on that flag.
The target build checks the P4 Arduino/IDF implementation and LVGL
linkage, not the actual touch or network runtime.

## Candidate build evidence

Local toolchain: PlatformIO 6.1.18 / pioarduino pinned platform /
LVGL 8.3.11; target `jc4880p4`. Exact public parent snapshot verified
against Git blob hashes before applying the hooks. No private Wi-Fi
profile file was present. No hardware was attached.

- Target build: **PASS**, final app SHA-256
  `5985eb1c966d0c24298c1ef14212be1f71a78eced919c5e63d362314b558b10d`.
- PlatformIO: 69,592 / 327,680 bytes reported RAM (21.2%),
  1,319,300 / 6,553,600 bytes app flash (20.1%).
- Wired Home source blob `d7855031e8aad346c01f81686a9ca100ddcfd94b`.
- Portable NH and 4C2 host tests, network list, shell metadata, entrypoint
  guard, local checker tests and wire tests: PASS.
- Existing WATCHTOWER status-adapter host suite was not run in this
  environment because cJSON development headers were unavailable.
- No runtime testing, flash, remote requests, or hardware touch claim.
