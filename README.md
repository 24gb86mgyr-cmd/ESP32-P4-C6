# wEXP-32 for ESP32-P4+C6

A P4+C6 firmware fork of [geo-tp/ESP32-Bit-Pirate v1.9](https://github.com/geo-tp/ESP32-Bit-Pirate/releases/tag/v1.9) for the Guition JC4880P443C_I_W. It keeps the Bit Pirate mode numbering and adds WEXP at Mode 26. The P4 runs the touchscreen terminal and the onboard C6 provides hosted Wi-Fi and BLE over SDIO.

**Working build-out:** see [ROADMAP.md](ROADMAP.md) · [BUILD.md](BUILD.md) · [docs/HARDWARE-GATE.md](docs/HARDWARE-GATE.md)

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

## Terminal quick reference · R01.6.3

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

```sh
pio run -e jc4880p4
pio run -e jc4880p4 -t upload
pio device monitor -e jc4880p4 -b 115200
```

Full steps: [BUILD.md](BUILD.md).

To embed a device-local STA profile, create the ignored file `include/WexpWifiProfile.h` with two declarations. Keep the resulting image private.

```cpp
static constexpr char wifiSsid[] = "YOUR_SSID";
static constexpr char wifiPassword[] = "YOUR_PASSWORD";
```

Run `m 14` or `m 26`, then `c` to connect, `s` for status, and `d` to disconnect. Enter the password only in the ignored build profile. A firmware image built with that profile contains the credential. A compatible C6 ESP-Hosted image is required for a successful association.

From R01.6.2 onward, enter `scan` or `f` at the WIFI or WEXP prompt for a passive check. With a profile, the console reports visibility and strongest signal in dBm for that network. Without a profile it reports only the visible access point count. Wait for completion before connecting. This check does not test the password.

## Web Serial and PULSE discovery

Open the [Bit-Pirate Web Serial Terminal](https://geo-tp.github.io/ESP32-Bit-Pirate/web-tools/web-serial-terminal/), select the board's USB serial port, and use 115200 baud, 8 data bits, no parity, 1 stop bit and no flow control. Leave local echo off because the firmware echoes input. CR, LF and CRLF are accepted. Press Enter for the current prompt. Use `version` to confirm the running build and `m 12` followed by `s` to inspect the USB console. Close any other serial monitor before connecting.

Enter `m 13`, then `i`, and wait for `[BLE] READY`. Run `scan pulse 15` to look for the exact advertised name `TJ37`. This mode sends BLE scan requests so it can see names delivered in scan responses. It does not pair or connect. A matching name is a discovery hint. The general `scan 15` command remains passive.

## Module status

| Modes | P4 implementation |
| --- | --- |
| 1 HiZ | Terminal startup, mode navigation, help, aliases, and status |
| 12 USB | Native USB serial console, status, version, and local ping |
| 13 Bluetooth | Hosted NimBLE initialization, status, passive discovery, and targeted PULSE discovery. Hardware validation pending |
| 14 Wi-Fi | Hosted STA connect, disconnect, and status code. Hardware validation pending |
| 26 WEXP | Hosted STA control and transport status. C5 and Pi backends pending |
| 2–11, 15–18 | Menu entries. The upstream bus, display, USB, and other peripheral handlers need a P4 transport and verified pins before use |
| 19–24 | Menu entries. Sub-GHz, RFID, RF24, FM, cellular, and LoRa need their corresponding peripherals or an expander backend |
| 25 Expander | Menu entry. Transport handler pending |
