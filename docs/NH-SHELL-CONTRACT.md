# NhShell contract — Home cards active (JANUS)

## Hardware evidence (HERON 2026-12-27)
Touch **works inside TERMINAL**. GT911 driver is **not** modified in this workstream.
Root cause of “other modules dead”: Home cards used `LV_STATE_DISABLED` and null callbacks.

## Commit
`eb40676ed8f6665dcea23cf18550f244e467f857` on `janus/home-cards-activate`

## Card behaviour
| i | Id | Action |
|--:|----|--------|
| 0 | TERMINAL | Open wEXP UI |
| 1 | BLE | `nh_p4_open_module(5)` or Terminal + Mode 13 hint |
| 2 | WIFI | module 7 or Terminal wifi hint |
| 3 | RADIO | module 4 or honest “no LoRa” panel |
| 4 | NETWORK | module 9 or C5/ARGUS note panel |
| 5 | SYSTEM | module 6 or heap/uptime overlay |

Hooks: weak `nh_p4_open_module`, `nh_shell_set_module_handler`.

## Not modified
`main.cpp`, GT911/`board_p4` touch, `src/nh_port/`.
