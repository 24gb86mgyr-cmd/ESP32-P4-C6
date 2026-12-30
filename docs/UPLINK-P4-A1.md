# P4 UPLINK A1 — native editor adapter

**Candidate only. No transport/server, enrollment, target build or physical
acceptance.** Broderick's neon P4 Home and PHOSPHOR NEON remain canonical.

## Provenance

- Parent P4 main `dea7500d60003d5b52875080fc4522f4ddc870cc`,
  original `src/main.cpp` blob `8ae5366e9f7123e97c40404fb493d25792979699`.
- Night-Heron merged PR #88 main
  `f9627b081edd33474733f1b4afd5b985df7f873c`.
  `LinkInput.h` (`c6eb8d002a7c8f17c1ec1fc8f20bae635bd9602f`) and
  `LinkSession.h` (`912dfba66e6e4678aba11916c4d151624efad491`)
  copied byte-for-byte to `src/nh_port/`; existing MIT notice
  `LICENSE-Night-Heron.txt` applies.
- `src/NhShell.cpp` (`796f34779529d21b0648393ec24a293224759ec0`)
  is entirely unchanged: no cards, artwork, geometry, colors or fonts changed.
  The native command engine and native submit function are also unchanged.

## Behavior and ownership

The adapter only accepts LinkInput events after an independently verified,
encrypted peer offer and physical confirmation. The future transport must
also require a locally armed window before listening/accepting enrollment.

The foreground editor verifies actual LVGL text/cursor against a bounded
ASCII integrity shadow. Text, backspace, left/right and Escape use normal
textarea operations; Enter calls the **same** native `submit()` ->
`execute()` as touchscreen input. A mismatched editor mutation aborts the
session rather than executing a truncated or changed draft.

The terminal header exposes a green `PAIR nnnnnn` control only for the
specific verified pending session; the six-digit channel-bound comparison
is a display check, never the sole authentication. A press captured for an
expired or changed offer cannot approve a different session. Once locally
approved, the virtual keyboard hides and `ADV / STOP` is visible. The
STOP action, touching the input or KYBD, local touchscreen keyboard, Home,
and USB input relinquish remote ownership before further remote drain.
An incomplete remote-only field is cleared; an unexpected new local draft
is preserved. Prior keyboard visibility is restored (private setup retains
its own keyboard). No Home or idle terminal styling changes are intended.

The P4 loop drains at most eight queued remote events per UI iteration.
If a remote command enters protected Wi-Fi setup or changes views, the
session terminates before subsequent remote input reaches the local field.
No additional command interpreter, remote shell, Wi-Fi settings, GPIO,
reboot, file operations or log streaming is introduced.

## GH-CP transport boundary

`src/nh_port/UplinkEndpoint.h` is the foreground API:
`nhUplinkOfferVerified(session,comparison)`, receive/heartbeat verified,
disconnect/fault, state/session query. **Never call from the socket task.**
The transport owns cryptographic verification, explicit local arm,
unique connection-bound session ID, secure comparison, worker mailbox,
close/revoke, and fault delivery. No worker may mutate LVGL or execute
commands. The worker's fault state (including mailbox overflow) must be
observed before any further foreground drain. Future wiring inserts the
bounded foreground mailbox pump just before the existing `uplink.tick()`
but checks local/USB override and worker faults before permitting any
remote events. Observe Idle/released state; close the channel and discard
stale messages. No uncertain-command retries. Credentials remain local.

A transport is intentionally absent in this draft; pairing control is
otherwise hidden and no network port is enabled. Production requires
target compile/link, secure channel integration, consent UI review and A1
physical acceptance against the exact board.

## Local verification

```sh
g++ -std=c++14 -Wall -Wextra -Werror -pedantic tests/uplink_keyboard.cpp -o /tmp/p4-uplink-keyboard
/tmp/p4-uplink-keyboard
python3 scripts/check_main_entrypoint.py
```

12 synthetic adapter scenarios passed on the host, including HELP once,
pairing and stale pending IDs, local/USB-equivalent override, sequence
gap, editor drops/mismatch, private setup and synchronous Home,
bounded drain, expiry/disconnect. AddressSanitizer and UBSan passed with
leak checking disabled for the host ptrace limitation. The mock editor
is NOT LVGL or the actual P4. Source audit verified the original native
dispatcher/submit unchanged, entrypoint guard PASS, no whitespace errors.
PlatformIO is unavailable in this execution environment; `pio run -e
jc4880p4` and physical display/touch/keyboard checks remain pending.
No merge, flash or deployment authorized.
