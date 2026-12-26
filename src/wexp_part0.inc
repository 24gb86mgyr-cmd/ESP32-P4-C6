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
static lv_obj_t *out,*in,*kb,*toggle,*prompt;
static bool visible=false, selecting=false;
static int mode=1;
static const char *modes[]={"HIZ","1WIRE","UART","HDUART","I2C","SPI","2WIRE","3WIRE","DIO","LED","INFRARED","USB","BLUETOOTH","WIFI","JTAG","I2S","CAN","ETHERNET","SUBGHZ","RFID","RF24","FM","CELL","LORA","EXPANDER","WEXP"};
static String logbuf,serialbuf,history;
static bool serialCR = false;
static bool serialOverflow = false;
static bool serialAtLineStart = true;
static bool serialOutputCR = false;

static void serialText(const String &text) {
    uint8_t bytes[128];
    size_t used = 0;
    for (unsigned i = 0; i < text.length(); ++i) {
        const char c = text[i];
        if (c == '\n' && !serialOutputCR) bytes[used++] = '\r';
        bytes[used++] = c;
        serialAtLineStart = c == '\n' || c == '\r';
        serialOutputCR = c == '\r';
        if (used >= sizeof(bytes) - 1) {
            Serial.write(bytes, used);
            used = 0;
        }
    }
    if (used) Serial.write(bytes, used);
}

static String displayInput() {
    String visibleLine=serialbuf;
    String key=serialbuf;
    key.trim();
    int end=key.indexOf(' ');
    if(end>=0) {
        key=key.substring(0,end);
        key.toLowerCase();
        if(key=="c"||key=="connect"||key=="conncect") {
            int start=0;
            while(start<(int)serialbuf.length() && serialbuf[start]==' ') ++start;
            for(unsigned i=start+key.length()+1;i<visibleLine.length();++i) visibleLine[i]='*';
        }
    }
    return visibleLine;
}

static void serialPrompt() {
    if (!serialAtLineStart) serialText("\n");
    serialText(selecting ? String("Mode number > ") : String(modes[mode - 1]) + "> ");
}
static void append(String s, bool mirror=true){logbuf+=s; if(logbuf.length()>12000)logbuf.remove(0,logbuf.length()-10000);lv_textarea_set_text(out,logbuf.c_str());lv_textarea_set_cursor_pos(out,LV_TEXTAREA_CURSOR_LAST);if (!mirror) return;if (!serialAtLineStart) serialText("\n");serialText(s);}
static void layout(bool show){visible=show; if(show)lv_obj_clear_flag(kb,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(kb,LV_OBJ_FLAG_HIDDEN);lv_obj_set_height(out,show?210:406);lv_obj_set_y(in,show?244:440);lv_obj_set_y(prompt,show?251:447);lv_label_set_text(lv_obj_get_child(toggle,0),show?"v HIDE":"^ KYBD");}

#include <atomic>
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "freertos/queue.h"

struct BleLine { char text[512]; };
static QueueHandle_t bleQueue = nullptr;
static std::atomic<bool> bleReady{false};
static std::atomic<bool> pulseScan{false};
static bool bleStarted = false;
static uint8_t ownAddrType;

static void bleOutput(const char *text) {
    BleLine line{};
    snprintf(line.text, sizeof(line.text), "%s", text);
    if (bleQueue) xQueueSend(bleQueue, &line, 0);
}

static void bleSync() {
    bleReady = ble_hs_id_infer_auto(0, &ownAddrType) == 0;
    bleOutput(bleReady ? "[BLE] READY\n" :
                         "[BLE] ADDRESS ERROR\n");
}

static void bleReset(int reason) {
    bleReady = false;
    char b[64];
    snprintf(b,sizeof(b),"[BLE] RESET %d\n",reason);
    bleOutput(b);
}

static void bleHostTask(void *) {
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static int bleEvent(struct ble_gap_event *event, void *) {
    if (event->type == BLE_GAP_EVENT_DISC) {
        const auto &d = event->disc;
        struct ble_hs_adv_fields fields = {};
        int rc = ble_hs_adv_parse_fields(
            &fields,d.data,d.length_data);

