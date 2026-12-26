# wEXP-32 for ESP32-P4+C6

A P4+C6 firmware fork of [geo-tp/ESP32-Bit-Pirate v1.9](https://github.com/geo-tp/ESP32-Bit-Pirate/releases/tag/v1.9) for the Guition JC4880P443C_I_W. It keeps the Bit Pirate mode numbering and adds WEXP at Mode 26. The P4 runs the touchscreen terminal and the onboard C6 provides hosted Wi-Fi and BLE over SDIO.

The STA connection loop in `src/WifiStation.cpp` is adapted from [WifiService.cpp at v1.9](https://github.com/geo-tp/ESP32-Bit-Pirate/blob/v1.9/src/Services/WifiService.cpp). The original MIT notice is in [LICENSE-ESP32-Bit-Pirate](LICENSE-ESP32-Bit-Pirate). The display and touch port uses the vendored Guition BSP and Espressif GT911 driver with their accompanying notices.

## Names and terms

| Name | Meaning |
| --- | --- |
| HERON | Project owner and hardware operator |
| WEXP-32 | The touchscreen and USB terminal running on the ESP32-P4 |
| C6 | The onboard ESP32-C6 radio coprocessor connected over SDIO |
| PULSE | Night Heron's watch integration. `TJ37` is the watch candidate seen in a Mac BLE scan |

## Upstream credit

Original project by [geo-tp and contributors](https://github.com/geo-tp/ESP32-Bit-Pirate/releases/tag/v1.9), MIT. The P4 build compiles the original [AliasManager and CommandHistoryManager sources and headers](https://github.com/geo-tp/ESP32-Bit-Pirate/tree/v1.9/src/Managers) unchanged in `src/Managers`. The P4 adapter normalizes command words, redacts connection arguments before history storage, and shares the dispatcher between touchscreen and Web Serial. The browser runs geo-tp’s hosted terminal directly.

## R01.6.7 Wi-Fi setup on the touchscreen

In modes 14 and 26, use `stop`, `e` or `d` to disable the station without deleting the profile. During a blocking scan the stop takes effect when the driver returns. Scanning disables automatic reconnect before station startup. The Arduino core can still retry the first failure once.

A profile contains one network name (SSID) and passphrase. A temporary profile lives in memory. A saved profile lives in nonvolatile storage (NVS) on the P4. A built-in profile is compiled into an image.

1. Use `m 14` or `m 26`, then `profile` to check which source is active. If connected, use `d` and wait for disconnection.
2. Type `setup` with no arguments. Enter the network name on the touchscreen and press ENTER. At PASS, enter the password on the touchscreen and press ENTER. Use 1–32 printable ASCII characters for the SSID and 8–63 for the passphrase. Case and spaces matter. DEL removes the last character. Submit an empty field to cancel, or use Ctrl+C over USB. Entry expires after two minutes of inactivity.
3. Use `scan profile`, wait for completion, then `c`. Check `diag` after the result. Credentials are never supplied as terminal arguments. USB commands are suspended during touchscreen entry.
4. To keep a successful connection profile across boots, use `save` after the station has obtained an IP address. It replaces the single saved profile. To discard a trial, disconnect first if needed, then use `restore` or restart. At startup the saved profile takes priority over the built-in one. Use `c` to connect.
5. While disconnected, `forget confirm` removes the NVS profile and returns to the built-in one if present. This is not a secure erase. It cannot remove credentials compiled into firmware.

For a build without embedded credentials, use `python3 tools/build_mac.py --no-profile --port /dev/cu.usbmodem101` with your actual port. This does not clear previously saved NVS data. The current build does not enable NVS encryption. Anyone with access to the flash may be able to recover saved credentials. Use a temporary profile for a borrowed access point.

For a connection failure such as 203, try a separate 2.4 GHz hotspot using `setup`. If it works, record the two `diag` outcomes before restoring the original profile. A successful second test narrows the investigation but does not establish a specific router fault.

## R01.6.5 Wi-Fi list

In Mode 14 (WIFI) or 26 (WEXP), type `scan` or `f` and wait for the result. This uses passive discovery adapted from [geo-tp’s v1.9 Wi-Fi service](https://github.com/geo-tp/ESP32-Bit-Pirate/blob/v1.9/src/Services/WifiService.cpp). The touchscreen and USB console display the same list, so serial logs can contain nearby network names.

| Command | Result |
| --- | --- |
| `scan`, `scan all`, `f` | List visible named networks by strongest signal first. An asterisk marks the configured SSID. |
| `nets`, `nets 2` | Show page one or two from the last full scan. Each page holds eight names. |
| `scan profile` | Replace the list with the previous summary-only check. The Mac diagnostic uses this form on R01.6.5. |
| `c` | Connect with the local build profile. Listing networks does not change the profile. |

Results use the first 256 driver entries. Repeated names collapse into one row with the strongest signal. Matching is case-sensitive. Blank names are omitted. The console escapes control characters, backslashes and non-ASCII bytes. Use `diag` to see the profile summary without printing the list. Neither scan verifies credentials.

## Station diagnostics

An SSID is the Wi-Fi network name. Association means the station joined the access point at the link layer. The IP event indicates that the station obtained a network address. The driver may report a disconnect reason separately from Arduino station status.

1. Enter `info` for the running firmware, chip, memory, and uptime.
2. Enter `m 14`, then `scan`. Wait for the result before issuing another radio command.
3. Enter `c` and wait for the connection result. Use `diag` on USB or the touchscreen to review the most recent scan and station events. The last scan remains in memory until another scan or reboot.
4. Status 6 means disconnected. A missing reason means no reason was captured. Association and IP observations describe events since the last connection request. Check `s` for the current link. The diagnostics do not independently prove the C6 firmware version or identify a bad password.

### Mac checks and private builds

Close other serial monitors first. With Python 3, run `python3 tools/check_p4.py --connect` from this checkout to check installed R01.6.3 through R01.6.7. It switches to Wi-Fi mode, scans, tries the stored station profile if disconnected and the scan finished or reported an error, and returns to HIZ on normal completion. Omit `--connect` to skip the connection attempt. Use `--offline` to skip optional advice from local Ollama model `athena:latest`. The model receives diagnostic labels only. Run `python3 tools/test_check_p4.py` for host tests.

With PlatformIO installed, `python3 tools/build_mac.py` verifies a temporary private R01.6.7 build and removes the image. To build and offer upload, supply `--port` followed by the current P4 device path. The helper prompts for the SSID and passphrase, checks the image for the version and profile bytes, and requires typing `FLASH` before upload. Firmware contains the password. Keep it private and rebuild after password changes. USB ports may change on reboot.

## Terminal quick reference · R01.6.7

| Input | Result |
| --- | --- |
| `ls`, `l`, `list` | All 26 modes, without changing the active mode |
| `ls -Al`, `ls-Al`, `ls -l` | Current mode marked with an asterisk, commands or Pending for each mode |
| `m 13`, `mode BLE`, `m bluetooth` | Select by number or name. Use `x` to return home |
| `help`, `h wifi`, `?` | Current mode or named mode help |
| `manual`, `man`, `j` | Operating instructions |
| `alias`, `dictionary`, `a`, `alias status` | List built-in aliases or look up a command or shortcut |
| `status` / `s`, `connect` / `c`, `disconnect` / `d` | Status and station controls. Connect and disconnect use modes 14 or 26 |
| `version`, `v`, `about` | Firmware revision or project credits and hardware |
| Up / Down, Backspace, Ctrl+C, `k` | Recall commands, edit the last character, cancel input, clear the display |

Command words, modes, options and aliases ignore case. SSIDs and passwords preserve case. The directory lists modes, not files. Reserved aliases do not activate pending protocols.

## Build and connect

Build with `pio run -e jc4880p4`. To embed a device-local STA profile, create the ignored file `include/WexpWifiProfile.h` with two declarations. Keep the resulting image private.

```cpp
static constexpr char wifiSsid[] = "YOUR_SSID";
static constexpr char wifiPassword[] = "YOUR_PASSWORD";
```

Run `m 14` or `m 26`, then `c` to connect, `s` for status, and `d` to disconnect. For runtime setup, enter the password only on the touchscreen. A firmware image built with that profile contains the credential. A compatible C6 ESP-Hosted image is required for a successful association.


## Web Serial and PULSE discovery

Open the [Bit-Pirate Web Serial Terminal](https://geo-tp.github.io/ESP32-Bit-Pirate/web-tools/web-serial-terminal/), select the board's USB serial port, and use 115200 baud, 8 data bits, no parity, 1 stop bit and no flow control. Leave local echo off because the firmware echoes input. CR, LF and CRLF are accepted. Press Enter for the current prompt. Use `version` to confirm the running build and `m 12` followed by `s` to inspect the USB console. Close any other serial monitor before connecting.

Enter `m 13`, then `i`, and wait for `[BLE] READY`. Run `scan pulse 15` to look for the exact advertised name `TJ37`. This mode sends BLE scan requests so it can see names delivered in scan responses. It does not pair or connect. A matching name is a discovery hint. The general `scan 15` command remains passive.

## Module status

Touch **MODULES** in the terminal header to open the carousel; select
**TERMINAL** to return without resetting the terminal. Finish or cancel Wi-Fi
profile entry before opening the carousel. The other carousel modules are
unavailable; their cards do not provide simulated or live telemetry.

| Modes | P4 implementation |
| --- | --- |
| 1 HiZ | Terminal startup, mode navigation, help, aliases, and status |
| 12 USB | Native USB serial console, status, version, and local ping |
| 13 Bluetooth | Hosted NimBLE initialization, status, passive discovery, and targeted PULSE discovery. Hardware validation pending |
| 14 Wi-Fi | Passive scan, hosted STA connect and disconnect, status, and event diagnostics. Hardware validation pending |
| 26 WEXP | Hosted STA control and transport status. C5 and Pi backends pending |
| 2–11, 15–18 | Menu entries. The upstream bus, display, USB, and other peripheral handlers need a P4 transport and verified pins before use |
| 19–24 | Menu entries. Sub-GHz, RFID, RF24, FM, cellular, and LoRa need their corresponding peripherals or an expander backend |
| 25 Expander | Menu entry. Transport handler pending |
