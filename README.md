# wEXP-32 for ESP32-P4+C6

A port of [geo-tp/ESP32-Bit-Pirate v1.9](https://github.com/geo-tp/ESP32-Bit-Pirate/releases/tag/v1.9) for the Guition JC4880P443C_I_W. It keeps the Bit Pirate mode numbering and adds WEXP at Mode 26. The P4 runs the touchscreen terminal and the onboard C6 provides hosted Wi-Fi and BLE over SDIO.

The STA connection loop in `src/WifiStation.cpp` is adapted from [WifiService.cpp at v1.9](https://github.com/geo-tp/ESP32-Bit-Pirate/blob/v1.9/src/Services/WifiService.cpp). The original MIT notice is in [LICENSE-ESP32-Bit-Pirate](LICENSE-ESP32-Bit-Pirate). The display and touch port uses the vendored Guition BSP and Espressif GT911 driver with their accompanying notices.

## Names and terms

| Name | Meaning |
| --- | --- |
| HERON | Project owner and hardware operator |
| WEXP-32 | The touchscreen and USB terminal running on the ESP32-P4 |
| C6 | The onboard ESP32-C6 radio coprocessor connected over SDIO |
| PULSE | Night Heron's watch integration. `TJ37` is the watch candidate seen in a Mac BLE scan |

## Build and connect

Build with `pio run -e jc4880p4`. To embed a device-local STA profile, create the ignored file `include/WexpWifiProfile.h` with two declarations. Keep the resulting image private.

```cpp
static constexpr char wifiSsid[] = "YOUR_SSID";
static constexpr char wifiPassword[] = "YOUR_PASSWORD";
```

Run `m 14` or `m 26`, then `c` to connect, `s` for status, and `d` to disconnect. Enter the password only in the ignored build profile. A firmware image built with that profile contains the credential. A compatible C6 ESP-Hosted image is required for a successful association.

In R01.6.2, enter `scan` or `f` at the WIFI or WEXP prompt for a passive check. With a profile, the console reports visibility and strongest signal in dBm for that network. Without a profile it reports only the visible access point count. Wait for completion before connecting. This check does not test the password.

## Web Serial and PULSE discovery

Open the [Bit-Pirate Web Serial Terminal](https://geo-tp.github.io/ESP32-Bit-Pirate/web-tools/web-serial-terminal/), select the board's USB serial port, and use 115200 baud. Press Enter for the current prompt. Use `version` to confirm the running build and `m 12` followed by `s` to inspect the USB console. Close any other serial monitor before connecting.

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
