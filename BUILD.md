# Build sheet — Guition JC4880P443C_I_W

## Prerequisites

- PlatformIO Core (CLI or VS Code)
- USB data cable to the P4 USB-JTAG port
- Compatible **ESP-Hosted C6** image on the onboard C6 (required for Wi-Fi/BLE association)

## Clone and build

```sh
git clone https://github.com/24gb86mgyr-cmd/ESP32-P4-C6.git
cd ESP32-P4-C6
pio run -e jc4880p4
```

Environment: `jc4880p4` in `platformio.ini`  
Platform pin: pioarduino `55.03.36-1` (Arduino-ESP32 3.x / IDF 5.x for ESP32-P4)  
Libs: vendored Guition BSP, GT911 touch, LVGL ~8.3

## Optional private STA profile (never commit)

```sh
mkdir -p include
cat > include/WexpWifiProfile.h << 'EOF'
#pragma once
static constexpr char wifiSsid[] = "YOUR_SSID";
static constexpr char wifiPassword[] = "YOUR_PASSWORD";
EOF
```

`include/WexpWifiProfile.h` is gitignored. Images built with this file contain the secret — keep them private.

## Upload and monitor

```sh
pio run -e jc4880p4 -t upload
pio device monitor -e jc4880p4 -b 115200
```

Web Serial alternative: [Bit-Pirate terminal](https://geo-tp.github.io/ESP32-Bit-Pirate/web-tools/web-serial-terminal/) at 115200 8N1, local echo off.

## First commands after boot

```text
version
ls -Al
m 14
scan
c
s
d
m 13
i
scan 15
```

Expect `[Wi-Fi] Connecting via hosted C6...` then IP or a hard failure status — not silence.

## Artifact hygiene

- Do not commit `include/WexpWifiProfile.h`
- Do not commit `.pio/`
- Record firmware `version` string and git SHA when reporting hardware results
