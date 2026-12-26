#include <Arduino.h>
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

static void serialPrompt() {
    if (!serialAtLineStart) serialText("\n");
    serialText(selecting ? String("Mode number > ") : String(modes[mode - 1]) + "> ");
}
static void append(String s){logbuf+=s; if(logbuf.length()>12000)logbuf.remove(0,logbuf.length()-10000);lv_textarea_set_text(out,logbuf.c_str());lv_textarea_set_cursor_pos(out,LV_TEXTAREA_CURSOR_LAST);if (!serialAtLineStart) serialText("\n");serialText(s);}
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

        char name[64] = "<unknown>";
        if (!rc && fields.name && fields.name_len) {
            size_t n = fields.name_len;
            if (n >= sizeof(name)) n = sizeof(name)-1;
            memcpy(name,fields.name,n);
            name[n] = 0;
            for(size_t i=0;i<n;i++)
                if(name[i]<32 || name[i]>126) name[i]='?';
        }

        if (pulseScan && strcmp(name, "TJ37") != 0) return 0;

        char b[512];
        int pos = snprintf(b,sizeof(b),
            "%02X:%02X:%02X:%02X:%02X:%02X\n"
            "RSSI=%d NAME=%s\nADV=",
            d.addr.val[5],d.addr.val[4],
            d.addr.val[3],d.addr.val[2],
            d.addr.val[1],d.addr.val[0],
            d.rssi,name);

        for(int i=0;i<d.length_data &&
            pos<(int)sizeof(b)-4;i++)
            pos+=snprintf(b+pos,sizeof(b)-pos,
                          "%02X",d.data[i]);

        snprintf(b+pos,sizeof(b)-pos,"\n\n");
        bleOutput(b);
    }

    if(event->type==BLE_GAP_EVENT_DISC_COMPLETE)
        bleOutput("[BLE] SCAN COMPLETE\n");

    return 0;
}

static bool bleCommand(String cmd) {
    cmd.toLowerCase();
    if(cmd.startsWith("ble ")) cmd=cmd.substring(4);

    if(cmd=="help") {
        append("init | status | scan [seconds] | scan pulse [seconds] | stop | exit\n");
    } else if(cmd=="init") {
        if(bleStarted) {
            append("[BLE] Already initialized\n");
            return true;
        }

        if(!bleQueue)
            bleQueue=xQueueCreate(32,sizeof(BleLine));

        if(!bleQueue) {
            append("[BLE] Queue allocation failed\n");
            return true;
        }

        append("[BLE] Initializing hosted C6...\n");
        Serial.printf("[diag %lu ms] nimble_port_init begin\r\n", millis());
        int rc=nimble_port_init();
        Serial.printf("[diag %lu ms] nimble_port_init end rc=%d\r\n", millis(), rc);

        if(rc) {
            append(String("[BLE] INIT FAILED ")+rc+"\n");
            return true;
        }

        bleStarted=true;
        ble_hs_cfg.sync_cb=bleSync;
        ble_hs_cfg.reset_cb=bleReset;
        Serial.printf("[diag %lu ms] NimBLE host task start begin\r\n", millis());
        nimble_port_freertos_init(bleHostTask);
        Serial.printf("[diag %lu ms] NimBLE host task start returned\r\n", millis());

    } else if(cmd=="status") {
        Serial.printf("[diag %lu ms] Mode 13 status output begin\r\n", millis());
        append(String("[BLE] initialized=")+
               (bleStarted?"YES":"NO")+
               " ready="+(bleReady?"YES":"NO")+"\n");
        Serial.printf("[diag %lu ms] Mode 13 status output end\r\n", millis());

    } else if(cmd=="scan" || cmd.startsWith("scan ")) {
        if(!bleReady) {
            append("[BLE] Run init and wait for READY\n");
            return true;
        }

        if (ble_gap_disc_active()) {
            append("[BLE] Scan already running. Use stop first.\n");
            return true;
        }

        String duration = cmd.substring(4);
        duration.trim();
        const bool pulse = duration == "pulse" || duration.startsWith("pulse ");
        if (pulse) {
            duration.remove(0, 5);
            duration.trim();
        }

        int seconds = 30;
        if (duration.length()) {
            seconds = 0;
            for (unsigned i = 0; i < duration.length(); ++i) {
                const char digit = duration[i];
                if (digit < '0' || digit > '9') {
                    seconds = 0;
                    break;
                }
                seconds = seconds * 10 + (digit - '0');
                if (seconds > 120) break;
            }
        }
        if (seconds < 1 || seconds > 120) {
            append("Usage: scan [pulse] [1-120 seconds]\n");
            return true;
        }

        // Search scan responses as well as advertisements for the watch name.
        struct ble_gap_disc_params params = {};
        params.passive = !pulse;
        params.filter_duplicates = 1;
        pulseScan = pulse;
        const int rc = ble_gap_disc(ownAddrType, seconds * 1000, &params, bleEvent, nullptr);
        append(String(pulse ? "[BLE] PULSE/TJ37 SCAN rc=" : "[BLE] SCAN rc=") + rc + "\n");

    } else if(cmd=="stop") {
        if(bleReady)
            append(String("[BLE] STOP rc=")+
                   ble_gap_disc_cancel()+"\n");
        else append("[BLE] Not ready\n");

    } else return false;

    return true;
}

static const char *aliases[][2]={{"a","dictionary"},{"c","connect"},{"d","disconnect"},{"e","stop"},{"f","scan"},{"g","characteristics"},{"h","help"},{"i","init"},{"j","manual"},{"k","clear"},{"l","list"},{"m","mode"},{"n","subscribe"},{"p","ping"},{"r","read"},{"s","status"},{"t","history"},{"u","services"},{"v","version"},{"w","write"},{"x","exit"}};
static void menu(){for(int i=0;i<26;i++)append(String(i+1)+". "+modes[i]+"\n");}
static void execute(String cmd){
 cmd.trim(); if(!cmd.length()){serialPrompt();return;}
 int space=cmd.indexOf(' '); String verb=space<0?cmd:cmd.substring(0,space); verb.toLowerCase();
 String args=space<0?String(""):cmd.substring(space+1); args.trim();
 for(auto &a:aliases)if(verb==a[0]){verb=a[1];break;}
 const String previous=history;
 // Never echo or store connection arguments, even when entered in the wrong mode.
 history=verb=="connect"?verb:cmd;
 if(mode==13) {
     if (!serialAtLineStart) serialText("\n");
     Serial.printf("[diag %lu ms] Mode 13 command echo begin\r\n", millis());
 }
 append(String(modes[mode-1])+"> "+history+"\n");
 if(mode==13)Serial.printf("[diag %lu ms] Mode 13 command echo end\r\n", millis());
 String modeOutput;
 String lower=verb+(args.length()?String(" ")+args:String(""));
 if(verb=="clear"||verb=="cls"){logbuf="";lv_textarea_set_text(out,"");}
 else if(verb=="dictionary"||verb=="dict"||verb=="alias"){append("ALIAS DICTIONARY\n");for(auto &a:aliases)append(String(a[0])+" = "+a[1]+"\n");append("Wi-Fi: c connects, d disconnects. BLE GATT commands pending\n");}
 else if(verb=="manual"||verb=="man"){append("wEXP-32 R01.6.2 OPERATING MANUAL\nTouch input to type; KYBD hides/shows keys.\nm lists modes; m N selects mode N. x returns to HIZ.\nh contextual help; a alias dictionary; k clears display.\nMode 13: i initializes C6 BLE; s checks readiness; f 30 scans for 30 seconds; e stops.\nUse scan pulse 15 to look for TJ37, including scan responses.\nMode 14: f scans; c [configured SSID] connects; s reports status; d disconnects.\nC6 runtime readiness must be verified. C5 TCP and Pi SSH pending.\nOther protocol handlers pending; menu is not proof of support.\nPROTOCOL DIRECTORY\n");menu();layout(false);}
 else if(verb=="help"){append("HELP: "+String(modes[mode-1])+"\nm [1-26] | s | k | x | j | a | v | t\n");if(mode==13)append("i init | f [1-120] scan | scan pulse [1-120] | e stop\nBLE GATT connection and enumeration pending.\n");else if(mode==12)append("s status | v version | p ping\n");else if(mode==14)append("f scan | c [configured SSID] | s status | d disconnect\n");else if(mode==26)append("f scan | c [configured SSID] | s transport status | d disconnect\n");else if(mode!=1)append("Protocol handler pending.\n");}
 else if(verb=="mode"&&!args.length()){selecting=true;menu();}
 else if(verb=="exit"){if(mode==13&&bleReady)ble_gap_disc_cancel();mode=1;selecting=false;}
 else if(verb=="mode"||selecting){String n=verb=="mode"?args:verb;bool numeric=n.length()>0;for(unsigned i=0;i<n.length();i++)if(!isDigit(n[i]))numeric=false;int v=n.toInt();if(numeric&&v>=1&&v<=26){if(mode==13&&v!=13&&bleReady)ble_gap_disc_cancel();mode=v;selecting=false;append(String(modes[v-1])+" selected\n");if(v!=1&&v!=12&&v!=13&&v!=14&&v!=26)append("Protocol handler pending.\n");}else append("Enter a mode number 1-26.\n");}
 else if(verb=="version")append("wEXP-32 R01.6.2\n");
 else if(verb=="history")append(previous+"\n");
 else if(verb=="ping")append("PONG LOCAL P4\n");
 else if(mode==12&&verb=="status")append("[USB] P4 USB-Serial/JTAG console, 115200 baud.\n");
 else if(mode==13&&bleCommand(lower)){}
 else if((mode==14||(mode==26&&verb!="status"))&&wifiStationCommand(verb,args,modeOutput)){append(modeOutput);}
 else if(verb=="status")append(String("P4 terminal ACTIVE\nC6 BLE initialized=")+(bleStarted?"YES":"NO")+" ready="+(bleReady?"YES":"NO")+"\n"+wifiStationStatus()+"C5 TCP / Pi SSH: pending\n");
 else if(verb=="scan"||verb=="ble")append("For BLE: m 13, i, wait for READY, then scan 15 or scan pulse 15. For Wi-Fi: m 14, then scan.\n");
 else append("UNAVAILABLE: command handler not integrated.\n");
 const String screenPrompt = selecting ? String("Mode #>") : String(modes[mode - 1]) + ">";
 lv_label_set_text(prompt, screenPrompt.c_str());
 serialPrompt();
}
static void submit(){String s=lv_textarea_get_text(in);lv_textarea_set_text(in,"");execute(s);}
static void style(lv_obj_t *o){lv_obj_set_style_bg_color(o,lv_color_hex(0x020906),0);lv_obj_set_style_text_color(o,lv_color_hex(0x36ff98),0);lv_obj_set_style_border_color(o,lv_color_hex(0x31885b),0);lv_obj_set_style_text_font(o,&lv_font_unscii_16,0);lv_obj_set_style_radius(o,3,0);}
static bool shift=false,sym=false;
static lv_obj_t *keyLabels[40];
static const char *normal="123456789 qwertyuiopasdfghjkl0zxcvbnm,./";
static const char *symbols="!@#$%^&*( -_=+[]{}|\\:;'\"<>?/~`zxcvbnm,./";
static void refreshKeys(){for(int i=0;i<40;i++){if(i==9)continue;char c=(sym?symbols:normal)[i];char text[2]={char(shift?toupper(c):c),0};lv_label_set_text(keyLabels[i],text);}}
static void keyevent(lv_event_t *e){int id=(intptr_t)lv_event_get_user_data(e);if(id==9)lv_textarea_del_char(in);else if(id==40){shift=!shift;refreshKeys();}else if(id==41){sym=!sym;refreshKeys();}else if(id==42)lv_textarea_add_char(in,'\t');else if(id==43)lv_textarea_add_char(in,' ');else if(id==44)lv_textarea_cursor_left(in);else if(id==45)lv_textarea_cursor_right(in);else if(id==46)submit();else{char c=(sym?symbols:normal)[id];lv_textarea_add_char(in,shift?toupper(c):c);shift=false;refreshKeys();}}
static void key(int id,int x,int y,int w,int h,const char *name){auto b=lv_btn_create(kb);style(b);lv_obj_set_style_bg_color(b,lv_color_hex(0x103322),0);lv_obj_set_style_border_width(b,1,0);lv_obj_set_style_bg_color(b,lv_color_hex(0x286344),LV_STATE_PRESSED);lv_obj_set_pos(b,x,y);lv_obj_set_size(b,w,h);auto l=lv_label_create(b);lv_label_set_text(l,name);lv_obj_center(l);if(id<40)keyLabels[id]=l;lv_obj_add_event_cb(b,keyevent,LV_EVENT_CLICKED,(void*)(intptr_t)id);}
static void keyboard(lv_obj_t *s){kb=lv_obj_create(s);style(kb);lv_obj_set_style_pad_all(kb,0,0);lv_obj_set_style_border_width(kb,0,0);lv_obj_clear_flag(kb,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_pos(kb,5,282);lv_obj_set_size(kb,790,195);for(int i=0;i<40;i++){int row=i/10,col=i%10;char t[2]={normal[i],0};key(i,col*(row==3?63:79),row*39,row==3?60:76,36,i==9?"DEL":t);}key(40,0,156,88,36,"SHIFT");key(41,91,156,72,36,"SYM");key(42,166,156,72,36,"TAB");key(43,241,156,236,36,"SPACE");key(44,480,156,72,36,"<");key(45,555,156,72,36,">");key(46,633,117,154,75,"ENTER");}
void setup(){
    Serial.begin(115200);
    Serial.printf("[diag %lu ms] wEXP-32 R01.6.2 diagnostic boot reset_reason=%d\r\n",
                  millis(), static_cast<int>(esp_reset_reason()));
    if(board_p4_display_init()!=ESP_OK)return;if(!lvgl_glue_start(false))return;lv_obj_t *s=lv_scr_act();style(s);lv_obj_clear_flag(s,LV_OBJ_FLAG_SCROLLABLE);auto title=lv_label_create(s);style(title);lv_label_set_text(title,"wEXP-32   R01.6.2");lv_obj_set_pos(title,10,8);toggle=lv_btn_create(s);style(toggle);lv_obj_set_size(toggle,120,30);lv_obj_set_pos(toggle,674,2);auto t=lv_label_create(toggle);lv_obj_center(t);lv_obj_add_event_cb(toggle,[](lv_event_t*){layout(!visible);},LV_EVENT_CLICKED,nullptr);out=lv_textarea_create(s);style(out);lv_obj_set_pos(out,5,34);lv_obj_set_width(out,790);lv_obj_clear_flag(out,LV_OBJ_FLAG_CLICK_FOCUSABLE);lv_obj_set_style_opa(out,LV_OPA_TRANSP,LV_PART_CURSOR);prompt=lv_label_create(s);style(prompt);lv_obj_set_x(prompt,8);lv_label_set_text(prompt,"HIZ>");in=lv_textarea_create(s);style(in);lv_textarea_set_one_line(in,true);lv_obj_set_size(in,680,36);lv_obj_set_x(in,114);lv_obj_set_style_anim_time(in,800,LV_PART_CURSOR);lv_obj_add_event_cb(in,[](lv_event_t*){layout(true);},LV_EVENT_CLICKED,nullptr);keyboard(s);layout(false);append("wEXP-32\nReady to board.\n\nP4 / C6 - Remote C5 - Remote Pi\nType 'm' for protocols 1-26 or 'help'.\nTouch the input field to type.\n\n");serialPrompt();}
void loop(){if(!out){delay(100);return;}lvgl_glue_handler();
    String wifiUpdate=wifiStationUpdate();
    bool receivedUpdate = wifiUpdate.length() != 0;
    if (receivedUpdate) append(wifiUpdate);
    if(bleQueue){
        BleLine line;
        for(int i=0;i<8;i++){
            if(xQueueReceive(bleQueue,&line,0)!=pdTRUE)break;
            append(String(line.text));
            receivedUpdate = true;
        }
    }
    if (receivedUpdate) serialPrompt();
    for(int budget=0;budget<128 && Serial.available();++budget){
        int c=Serial.read();
        if(c=='\n' && serialCR){serialCR=false;continue;}
        serialCR=(c=='\r');
        if(c=='\r'||c=='\n'){
            if (serialOverflow || !serialbuf.length()) serialText("\n");
            if(serialOverflow){append("ERROR: command too long\n");serialPrompt();}
            else execute(serialbuf);
            serialbuf="";serialOverflow=false;
        }else if(c==8||c==127){
            if(!serialOverflow && serialbuf.length())serialbuf.remove(serialbuf.length()-1);
        }else if(c==3){serialbuf="";serialOverflow=false;serialText("\n");serialPrompt();}
        else if(c>=32&&c<=126){
            if(serialbuf.length()<512 && !serialOverflow)serialbuf+=(char)c;
            else serialOverflow=true;
        }
    }delay(5);}
