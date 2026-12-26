// WEXP-32, a P4+C6 fork of geo-tp/ESP32-Bit-Pirate v1.9 (MIT).
// Original command managers in src/Managers. See LICENSE-ESP32-Bit-Pirate.
#include <Arduino.h>
#include "Managers/AliasManager.h"
#include "Managers/CommandHistoryManager.h"
static AliasManager aliasManager;
static CommandHistoryManager recall;
#include <lvgl.h>
#include "esp_system.h"
#include "board_p4.h"
#include "lvgl_glue.h"
#include "WifiStation.h"
#include "NhShell.h"
static lv_obj_t *out,*in,*kb,*toggle,*prompt;
static bool visible=false, selecting=false;
static int mode=1;
static const char *modes[]={"HIZ","1WIRE","UART","HDUART","I2C","SPI","2WIRE","3WIRE","DIO","LED","INFRARED","USB","BLUETOOTH","WIFI","JTAG","I2S","CAN","ETHERNET","SUBGHZ","RFID","RF24","FM","CELL","LORA","EXPANDER","WEXP"};
static String logbuf,serialbuf,history;
static bool serialCR = false;
static bool serialOverflow = false;
static bool serialAtLineStart = true;
static bool serialOutputCR = false;

// PLACEHOLDER - full file follows in next commit if truncated
