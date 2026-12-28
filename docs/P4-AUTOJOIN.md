# Resident C6 STA and boot join

The observed stop/scan sequence failed at ESP-Hosted transport reconfiguration
after Arduino STA was disabled. Keep the hosted station initialized for the
life of the P4 boot. Disconnect the association, not the hosted transport.
Do not disconnect a freshly started idle station before the first connect.
A failed initial hosted initialization is reported; no second SDIO init attempt
is made from this module.

Boot join is asynchronous after the UI is ready. A valid configured primary
profile is tried first, then up to two explicitly configured private alternates
in order. A single directed strategy is submitted for each visible compatible
BSS; the Arduino core may perform its own first-disconnect retry. Missing
profiles are skipped, and the boot cycle stops on IP acquisition, operator stop,
or exhaustion. Manual connect retains the previous directed/undirected
strategies. No arbitrary networks are joined. A private header may define
WEXP_PRIVATE_BOOT_FALLBACKS as a brace-enclosed array of up to two SSID/PSK
pairs. Public images contain no built-in profile; a previously saved profile
can still auto-join. Never commit private headers or binaries.

The app does not disable STA or deliberately reinitialize ESP-Hosted. A real
transport failure still requires a cold boot. This change does not guarantee
AP acceptance or repair C6 slave firmware. The external C5 bridge remains a
separate service requiring a configured endpoint.

Hardware acceptance: cold power-on with a configured AP available; no input;
one automatic join sequence; association and address acquired; stop then scan
should work without SDIO teardown or reinitialization; touch and Home modules
unchanged. No test credentials or raw logs in public reports.
