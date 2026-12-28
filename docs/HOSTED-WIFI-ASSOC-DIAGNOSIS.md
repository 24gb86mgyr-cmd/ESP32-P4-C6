# Hosted C6 association investigation — JANUS + ARGUS

Based on JANUS candidate `42f068077fc1b9f6f36e20f5ab65523724298e0e`
and merged PR #27 (`47a47f71537d5d5eac5527f14fc229e0a9b05b92`).

## Evidence and limits

Scanning sees the target AP at usable signal, confirming that scan requests
and results cross SDIO and the C6 radio can receive beacon frames.
This does not certify transmission, association, authentication or DHCP.
Earlier events did not observe association or IP; reasons 201, 205 and 1
do not establish an incorrect password or a failing radio. Reason 201 can
also reflect an AP that disappeared, filtering, or connect-time BSS selection.

## Candidate

- Retains the prior private embedded profile precedence and WPA2 minimum.
- Direct IDF `esp_wifi_set_protocol(WIFI_IF_STA, B|G|N)` rather than a
  nonexistent Arduino `WiFi.setProtocol` member in core 3.3.6. Reports
  the prior/readback masks and return codes. BGN is an experimental
  compatibility control, not a proven 11ax root cause. If the remote
  operation fails or readback disagrees, the protocol is unconfirmed.
- Captures the Arduino hosted host/C6 versions after STA starts. Zero is
  reported as unknown (not proof of a version mismatch). No automatic
  coprocessor update.
- Reports pre-association scan return code, exact SSID match count,
  strongest matching RSSI, eligible selected channel and auth classes.
  The BSSID and both credential strings are never printed.
- For each of the existing at-most-two explicit strategies: configure
  STA/DHCP with `tryConnect=false`, read the configured station state
  back through the remote API, compare SSID and passphrase in RAM, wipe
  the readback buffer, then issue exactly one `esp_wifi_connect()`.
  Readback result/match fields are evidence only: a remote implementation
  may redact or omit the password; a mismatch does not prove a bad PSK.
  `config_ok=1` means Arduino accepted configuration; `connect_rc=0`
  means the connect request was accepted, not association success.
- Independent directed/undirected event, first/last reason and status
  evidence. `-1` means not observed/not called. Arduino may internally
  retry its first connection despite setAutoReconnect(false); this patch
  does not claim exactly one RF association frame per strategy.

## Acceptance

Cold boot, avoid BLE init, select Mode 14, enter `c` once, wait for both
strategies to finish and enter `diag`. Record only sanitized diagnostic
lines, not SSIDs, passwords, addresses or raw serial captures. The
diagnostic reports scan failures separately from no exact SSID match.
Look at each strategy's results; a generic reason alone is not a diagnosis.
If scan, payload readback and connect RPC succeed, but no association is
observed, isolate with a known WPA2 2.4 GHz test AP before a C6 firmware
change. If association is observed and IP is absent, investigate DHCP/
netif separately. Test Mode 13 BLE independently.

No touch, Home, keyboard, ADV module, NVS clearing, bootloader, C6 OTA,
security-threshold downgrade or blind repeated retry changes. Public
build excludes the private profile. No hardware result is asserted.
