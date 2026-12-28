# NH-NEXUS v1 — WEXP client candidate

ARGUS lane. Based on the resident C6 station candidate, with changes limited to
an NH1 client, the existing NimBLE dispatch and a Wi-Fi boot-cycle cancellation
hook (no SDIO teardown). No credentials/peer addresses in source.

## Contract

Service `6f1c5a10-45c7-4e84-93d0-ca4d2afac601`, RX `...c602` write with
response, TX `...c603` indications. Service UUID is required in advertisements;
the name alone is not trusted. One connection, one transaction at a time.
`NH1 <8 uppercase hex ID> <OP>\n` and
`NH1 <ID> OK|ERR <decimal byte length>\n<UTF-8 JSON object>`.
20-byte chunks, 128-byte request, 64-byte header including newline,
1024-byte response payload; two-second partial timeout and ten-second
transaction deadline. Supported operations: PING, STATUS, NEXUS_STATUS,
C5_STATUS. No arbitrary command or socket tunneling.

## Security and lifecycle

Normal discovery connects only to the explicitly enrolled peer identity.
Authenticated Secure Connections, bonding, encryption and 16-byte key size
are required before discovery/requests. First enrollment only within a bounded
120-second explicit local window. Numeric comparison must match the Pi's
authorized pairing agent; no Just Works, automatic confirmation, or silent
replacement of bonds. The pinned identity is saved only after authenticated
PING; peer authorization and bond identity are independent of IP.

The existing UI runs first. Boot auto-connect is **off by default** until
successful local enrollment and a separate explicit opt-in. An armed boot
guard is saved before automatic startup and cleared only after verified PING.
If a previous boot did not verify PING, the next boot suppresses auto-connect
to protect the dashboard; manual enrollment/start is still available. NEXUS
uses display/yes-no pairing. Pi must implement the matching pairing agent.
NVS persists peer and autostart preferences; the NimBLE stack owns bond keys.
No firmware or gateway behavior is considered validated until physical tests.

Host event loop owns radio/GATT state. Foreground queues commands and renders
bounded output; no LVGL calls in callbacks. Service discovery, characteristic
properties, CCCD, security, transaction ID, response lengths, UTF-8, JSON
nesting and JSON object type are checked. Exponential retry intervals are
bounded to 32s. Existing manual BLE scans and Wi-Fi connect/scan are blocked
while NEXUS owns the radio. Transport loss marks NEXUS unready, without SDIO
reinit. Legacy TCP is preserved. Existing C5 STATUS/PING UI actions request
C5_STATUS when NEXUS is ready; response is explicitly labeled C5_STATUS,
never a fabricated PONG. Other mesh and forecast commands remain on their
existing paths until separate contract operations are agreed.

## Hardware acceptance — review only, no flash in this PR

After the Pi gateway passes its own trusted enrollment/indication acceptance,
use an explicitly approved candidate (not a private credentials artifact).
With the Pi pairing agent in its authorized enrollment window, open
Network and tap PAIR. Compare the six digits displayed on both devices.
Tap NUMBERS MATCH only if they agree. REJECT ends enrollment. The comparison
stays on screen and is never sent through the console by this touch path.
After authenticated PING and peer persistence, ENABLE AUTO opts into
subsequent boot discovery. DISABLE AUTO affects future boots. STOP NX ends
the current session. START NX reconnects an enrolled peer.
The Network Home badge shows NX READY after gateway verification, NX BUSY
during discovery or recovery, and NX IDLE for an inactive saved peer.
Gateway readiness says nothing about the freshness of C5 telemetry.
The terminal equivalents remain available. Verify authenticated PING, then NH NEXUS STATUS,
NH NEXUS NEXUS_STATUS, NH NEXUS C5_STATUS. Check that no P4 IP is required,
the UI remains responsive, disconnect/reconnect works, and wrong-peer pairing
is rejected. Only then enable NH NEXUS AUTO ON and reboot. AUTO OFF disables
future autonomous startup; STOP closes the current session. An enrolled
identity cannot be replaced silently; administrative re-enrollment/bond
removal workflow remains a follow-up. No credential entry on normal boot.

## Build and interoperability

```sh
c++ -std=c++14 -Wall -Wextra -Werror -Isrc tests/nh_nexus_frame_test.cpp -o /tmp/nh1-test
/tmp/nh1-test
pio run -e jc4880p4
python3 tools/check_nh1_compat.py /path/to/JANUS/nh_nexus/protocol.py
```

Cross-language check against JANUS initial branch commit
`9e72bf9175a8a4c33b77217e33f7ca7ad34af1e8`: all seven response vectors
passed; three of four requests passed. C5_STATUS rejected by server lexical
validation of operation names (digit 5 omitted). Correcting only the lexical
set in a local simulation makes four of four pass. Server patch and physical
radio tests remain outstanding. Client also requires stronger peer
authorization than a link-encryption-only server. See review/coordination
findings; do not loosen the P4 security gate.
