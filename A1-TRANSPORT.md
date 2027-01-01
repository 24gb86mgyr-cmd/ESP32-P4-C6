# P4 A1 TLS server (stacked draft; not flash-ready)

Baseline: P4 PR #36 (c766a4b570915b3e85eeccf0e08f3e333ccf7031).
Canonical LinkWire.h copied byte-for-byte from NH handoff.

- TLS 1.2 PSK, TLS_PSK_WITH_AES_128_GCM_SHA256, identity nh-adv-a1.
- Bind TCP 7443 to the active station address only after explicit PAIR ADV.
- One connection per arm; local six-digit comparison, physical approval, then READY.
- 19-byte wire records; 16-record mailbox, eight-event canonical drain budget
  (new server forwards just one per foreground cycle). Invalid direction, session,
  framing, END, overflow, loss of link, timeout, and local override revoke.
- No retransmission, no plaintext fallback, no interpreter, no change to neon
  home cards or existing command engines.
- Local credential header include/UplinkLocal.h only (ignored; never commit):
  static constexpr uint8_t NH_UPLINK_PSK[32] = { /* private random bytes */ };
  Include <stdint.h> in that header. Generate once using OS CSPRNG and use the same
  random material on the ADV. Keep credential-containing binaries private.
  Missing header disables transport and hides pairing control. This is lab-only
  provisioning; production secure-storage and revocation require separate review.
- Early P4 SAR ADC entropy: explicit bootloader_random_enable/disable before
  display/Wi-Fi init, then CTR-DRBG. If early entropy or setup fails, no listener.
  Validate compatibility with pinned P4 Arduino/IDF and startup ADC state.
- Random 64-bit boot start and monotonic session IDs per boot. Across reboot
  collision is probabilistic; TLS connection binding prevents stale-record
  acceptance from a previous authenticated stream.
- Fault cancels mailbox before socket cleanup; foreground checks again before
  native drain. A command already dispatched cannot be undone.

## Evidence

Actual g++ C++14 -Wall -Wextra -Werror -pedantic -pthread host executables:
- uplink_keyboard.cpp: 12 scenarios PASS
- uplink_pairing.cpp: idle deny, one-shot, expiry, cancellation, wrap, rearm PASS
- uplink_server_mailbox.cpp: 11 scenarios PASS (includes modeled HELP once;
  not live P4 dispatch, not a TLS test)
- Neither TLS source nor firmware has compiled in a target environment.
- Need target mbedTLS 3.6.5 feature/API/link verification, P4 RNG compatibility,
  measured heap/stack/handshake timing, real ADV peer, and physical A1 test.
- No merge/flash authorization implied.

Build locally with the ignored private header present so the actual TLS code
compiles. Do not treat an unprovisioned/default build as TLS qualification.
For the P4 pinned environment: pio run -e jc4880p4 -j 2.
