# wEXP-32 for ESP32-P4+C6

A port of [geo-tp/ESP32-Bit-Pirate v1.9](https://github.com/geo-tp/ESP32-Bit-Pirate/releases/tag/v1.9) for the Guition JC4880P443C_I_W. It keeps the Bit Pirate mode numbering and adds WEXP at Mode 26. The P4 runs the touchscreen terminal and the onboard C6 provides hosted Wi-Fi and BLE over SDIO.

The STA connection loop in `src/WifiStation.cpp` is adapted from [WifiService.cpp at v1.9](https://github.com/geo-tp/ESP32-Bit-Pirate/blob/v1.9/src/Services/WifiService.cpp). The original MIT notice is in [LICENSE-ESP32-Bit-Pirate](LICENSE-ESP32-Bit-Pirate). The display and touch port uses the vendored Guition BSP and Espressif GT911 driver with their accompanying notices.

## Build and connect

Build with `pio run -e jc4880p4`. To embed a device-local STA profile, create the ignored file `include/WexpWifiProfile.h` with two declarations. Keep the resulting image private.

```cpp
static constexpr char wifiSsid[] = "YOUR_SSID";
static constexpr char wifiPassword[] = "YOUR_PASSWORD";
```

Run `m 14` or `m 26`, then `c` to connect, `s` for status, and `d` to disconnect. The terminal uses the compiled profile and does not take a password as a command argument. A compatible C6 ESP-Hosted image is required for a successful association.

## Module status

| Modes | P4 implementation |
| --- | --- |
| 1 HiZ | Terminal startup, mode navigation, help, aliases, and status |
| 13 Bluetooth | Hosted NimBLE initialization, status, and passive discovery code. Hardware validation pending |
| 14 Wi-Fi | Hosted STA connect, disconnect, and status code. Hardware validation pending |
| 26 WEXP | Hosted STA control and transport status. C5 and Pi backends pending |
| 2–12, 15–18 | Menu entries. The upstream bus, display, USB, and other peripheral handlers need a P4 transport and verified pins before use |
| 19–24 | Menu entries. Sub-GHz, RFID, RF24, FM, cellular, and LoRa need their corresponding peripherals or an expander backend |
| 25 Expander | Menu entry. Transport handler pending |
