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
#include "nh_port/NhPort.h"
#include "nh_port/NexusBle.h"
#include "nh_port/NhPanel.h"
#include "NhShell.h"
#include "nh_port/UplinkKeyboard.h"
#include "nh_port/UplinkEndpoint.h"
#include "nh_port/UplinkPairing.h"
#include "nh_port/UplinkServer.h"
#include "nh_port/UplinkNav.h"
#include "nh_port/UplinkForeground.h"
#include "nh_port/UplinkMirror.h"
#include "nh_port/NhSharedDict.h"
static void uplinkLocalAction();
static NHUplink::RemoteTransition uplinkTransition;
static lv_obj_t *out,*in,*kb,*toggle,*prompt;
static bool visible=false, selecting=false;
static int mode=1;
static const char *const *modes=NHShared::modeNames;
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
        if(key=="c"||key=="connect"||key=="conncect"||key=="setup"||key=="password"||key=="pass"||key=="psk"||key=="passwd") {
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
static void append(String s, bool mirror=true){nhPanelAppend(s);logbuf+=s; if(logbuf.length()>12000)logbuf.remove(0,logbuf.length()-10000);lv_textarea_set_text(out,logbuf.c_str());lv_textarea_set_cursor_pos(out,LV_TEXTAREA_CURSOR_LAST);if (!mirror) return;if (!serialAtLineStart) serialText("\n");serialText(s);}
static bool credentialKeys=false;
static void layout(bool show){if(credentialKeys)show=true;visible=show; if(show)lv_obj_clear_flag(kb,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(kb,LV_OBJ_FLAG_HIDDEN);if(credentialKeys&&kb)lv_obj_move_foreground(kb);lv_obj_set_height(out,show?210:406);lv_obj_set_y(in,show?244:440);lv_obj_set_y(prompt,show?251:447);lv_label_set_text(lv_obj_get_child(toggle,0),show?"v HIDE":"^ KYBD");}
static void nh_layout() {
    if (nh_shell_is_terminal()) layout(visible);
    else uplinkLocalAction();
}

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
static bool nexusBootPending=false;
static String nexusStartPending;
static uint32_t nexusStartAt=0;
static uint8_t ownAddrType;

static void bleOutput(const char *text) {
    BleLine line{};
    snprintf(line.text, sizeof(line.text), "%s", text);
    if (bleQueue) xQueueSend(bleQueue, &line, 0);
}

static void bleSync() {
    const bool ok=ble_hs_id_infer_auto(0, &ownAddrType) == 0;
    if(ok)nhNexusHostSync(ownAddrType);
    bleReady=ok;
    bleOutput(bleReady ? "[BLE] READY\n" :
                         "[BLE] ADDRESS ERROR\n");
}

static void bleReset(int reason) {
    bleReady = false;
    nhNexusHostReset();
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
        nhNexusConfigureSecurity();
        ble_hs_cfg.sync_cb=bleSync;
        ble_hs_cfg.reset_cb=bleReset;
        Serial.printf("[diag %lu ms] NimBLE host task start begin\r\n", millis());
        nimble_port_freertos_init(bleHostTask);
        Serial.printf("[diag %lu ms] NimBLE host task start returned\r\n", millis());

    } else if(cmd=="status") {
        append(String("[BLE] initialized=")+
               (bleStarted?"YES":"NO")+
               " ready="+(bleReady?"YES":"NO")+"\n");

    } else if(cmd=="scan" || cmd.startsWith("scan ")) {
        if(nhNexusOwnsRadio()||nexusStartPending.length()){append("[BLE] NEXUS owns the radio. Stop NEXUS first.\n");return true;}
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
        if(nhNexusOwnsRadio()||nexusStartPending.length()){append("[BLE] Use NH NEXUS STOP for the gateway.\n");return true;}
        if(bleReady)
            append(String("[BLE] STOP rc=")+
                   ble_gap_disc_cancel()+"\n");
        else append("[BLE] Not ready\n");

    } else return false;

    return true;
}

// Enroll explicitly once; autonomous starts require successful enrollment and
// operator opt-in. Never start BLE while the Wi-Fi worker is active.
static void nexusStart(const String &which) {
    if(nhNexusOwnsRadio()||nexusStartPending.length()){append(nhNexusLinkStatus());return;}
    if(!wifiCanChangeProfile()){append("[NEXUS] Wi-Fi operation active. Disconnect first.\n");return;}
    if(bleReady&&ble_gap_disc_active()){append("[NEXUS] Stop manual BLE scan first.\n");return;}
    wifiStationCancelBootJoin();
    if(!bleStarted)bleCommand("init");
    if(!bleStarted){append("[NEXUS] BLE initialization failed; UI preserved.\n");return;}
    if(bleReady){String result;nhNexusCommand(which,result);append(result);}
    else {nexusStartPending=which;nexusStartAt=millis();append("[NEXUS] Waiting for BLE host\n");}
}

static bool nexusDispatch(const String &verb,const String &args) {
    if(verb!="nh")return false;
    String a=args;a.trim();a.toUpperCase();
    if(a=="NEXUS"||a.startsWith("NEXUS ")){
        String sub=a=="NEXUS"?"":a.substring(6);
        if(sub=="START"||sub=="ENROLL"){nexusStart(sub);return true;}
        if(sub=="STOP"){nexusStartPending="";nexusBootPending=false;}
        String result;nhNexusCommand(sub,result);append(result);return true;
    }
    // Keep TCP the original fallback; C5 status runs via authenticated NEXUS
    // if that transport is actually READY. Never label a NEXUS PING as C5 PONG.
    if((a=="C5 STATUS"||a=="C5 PING")&&nhNexusReady()){
        String result;nhNexusCommand("C5_STATUS",result);append(result);return true;
    }
    if(a=="C5 LINK"&&nhNexusOwnsRadio()){append(nhNexusLinkStatus());return true;}
    if(a=="C5 RESULT"&&nhNexusOwnsRadio()){String result;nhNexusCommand("C5_RESULT",result);append(result);return true;}
    if(a=="C5 CANCEL"&&nhNexusOwnsRadio()){append("[NEXUS] NH1 requests time out within 10 seconds; use NH NEXUS STOP to close the link.\n");return true;}
    return false;
}
static const char *aliases[][2]={{"a","dictionary"},{"c","connect"},{"d","disconnect"},{"e","stop"},{"f","scan"},{"g","characteristics"},{"h","help"},{"i","init"},{"j","manual"},{"k","clear"},{"l","list"},{"m","mode"},{"n","subscribe"},{"p","ping"},{"r","read"},{"s","status"},{"t","history"},{"u","services"},{"v","version"},{"w","write"},{"x","exit"}};
static constexpr char releaseName[] = "wEXP-32 R01.6.7";
static const char *modeInfo(int n) {
    switch (n) {
        case 1: return "Home console";
        case 12: return "USB Serial | status, ping";
        case 13: return "BLE | init, status, scan, stop";
        case 14: return "Wi-Fi | setup, c, scan, nets, status, diag, stop";
        case 26: return "Station + system status | setup, c, scan, nets, stop";
        default: return "Pending";
    }
}

static void menu(bool detail=false) {
    String page = detail ? "MODE DIRECTORY (* current)\n" : "MODES\n";
    for(int n=1; n<=26; ++n) {
        if(detail) page += n==mode ? "* " : "  ";
        page += String(n)+". "+modes[n-1];
        if(detail) page += String("  ")+modeInfo(n);
        page += "\n";
    }
    append(page);
}

static void listModes(String flags) {
    flags.toLowerCase();
    bool detail=false;
    while(flags.length()) {
        int end=flags.indexOf(' ');
        String opt=end<0?flags:flags.substring(0,end);
        if(opt=="-l"||opt=="-al"||opt=="-la") detail=true;
        else if(opt!="-a") { append("Usage: ls [-a] [-l] or ls -Al\n"); return; }
        if(end<0) break;
        flags.remove(0,end+1);
        flags.trim();
    }
    menu(detail);
}

static void dictionary(String query) {
    query.toLowerCase();
    String page="ALIAS DICTIONARY | short = command\n";
    bool found=false;
    for(auto &a:aliases) {
        if(query.length() && query!=a[0] && query!=a[1]) continue;
        page += String(a[0])+" = "+a[1]+"\n";
        found=true;
    }
    if(!found) {append("Unknown alias. Type alias for the dictionary.\n");return;}
    if(!query.length()) page += "alias, aliases, dict = dictionary | ? = help\n"
        "man = manual | ls = list | cls = clear | ver = version\n"
        "g, n, r, u, w are reserved. BLE pairing is pending.\n";
    append(page);
}

static void helpPage(int n) {
    append(String("HELP | ")+modes[n-1]+" | "+modeInfo(n)+"\n"
        "ls -Al modes | m N select | x home | s status\n"
        "alias [name] dictionary | j manual | about | v version\ninfo hardware and memory | diag Wi-Fi events\n"
        "k clear | t previous command | p local ping\n");
    if(n==13) append("i then wait for READY | f 15 or f pulse 15 | e stop\n");
    if(n==14||n==26) append("f scan | nets [page] | scan profile | c connect | d disconnect | stop (e)\nsetup on panel | profile | save | restore | forget confirm\ndiag shows profile, last scan and station events\n");
}

static void manualPage() {
    append(String(releaseName)+" | MANUAL\n"
        "P4 runs the terminal. C6 provides Wi-Fi and BLE.\n"
        "BLE means Bluetooth Low Energy. SSID is the Wi-Fi name.\n"
        "1. Type ls -Al to see all modes and pending handlers.\n"
        "2. Use m 13 or m bluetooth. Type h for mode help.\n"
        "3. Enter i, wait for [BLE] READY, then scan 15.\n"
        "   scan pulse 15 looks for TJ37. It does not pair.\n"
        "   Duration 1-120 seconds, default 30. e stops.\n"
        "4. m 14 then f lists networks. * marks your profile.\n   nets 2 shows page 2. scan profile checks only your SSID.\n"
        "   c uses the local build profile. s checks the link.\n"
        "   setup: enter SSID and password on panel, then c.\n   save keeps a connected profile in device flash.\n   diag shows station events. stop, e or d disconnect. Never type passwords.\n"
        "5. m 12 then s checks USB. m 26 then s shows system status.\n"
        "6. x returns home. alias lists shortcuts. k clears output.\n"
        "Commands ignore case. Wi-Fi names retain case.\n");
    layout(false);
}

static int modeNumber(String name) {
    name.toLowerCase();
    if(name=="ble") return 13;
    for(int n=1;n<=26;++n)
        if(name==String(n)||name.equalsIgnoreCase(modes[n-1])) return n;
    return 0;
}

// Profile entry is local to the panel. Passphrases never enter LVGL text,
// the serial line editor, command echo, or the shared history manager.
enum class Entry { None, Name, Secret };
static Entry entry = Entry::None;
static char draftName[33], draftKey[64];
static unsigned used;
static unsigned long lastKey;

static void finishEntry(const String &message) {
    credentialKeys=false;
    entry=Entry::None;
    for (volatile char &c : draftKey) c=0;
    memset(draftName,0,sizeof(draftName));
    used=0;
    lv_textarea_set_text(in,"");
    lv_label_set_text(prompt,(String(modes[mode-1])+">").c_str());
    append(message);
    serialPrompt();
}

static void profileKey(int id, char value) {
    lastKey=millis();
    lv_textarea_set_cursor_pos(in,LV_TEXTAREA_CURSOR_LAST);
    char *field=entry==Entry::Name ? draftName : draftKey;
    if (id==46) {
        if (!used) {finishEntry("[Wi-Fi] Setup canceled.\n");return;}
        if (entry==Entry::Name) {
            entry=Entry::Secret;
            used=0;
            lv_textarea_set_text(in,"");
            lv_label_set_text(prompt,"PASS>");
            append("[Wi-Fi] Password on touchscreen only. 8-63 characters. Empty ENTER cancels.\n");
        } else if (used<8) append("[Wi-Fi] Too short. Use at least 8 characters.\n");
        else finishEntry(wifiUseTemporary(draftName,draftKey));
        return;
    }
    if (id==9) {
        if (used) {field[--used]=0;lv_textarea_del_char(in);}
        return;
    }
    if (value<32 || value>126) return;
    if (used >= (entry==Entry::Name ? 32u : 63u)) {
        append("[Wi-Fi] Length limit reached. Character ignored.\n");
        return;
    }
    field[used++]=value;
    field[used]=0;
    lv_textarea_add_char(in,entry==Entry::Secret?'*':value);
}

// NH MODE <n> reaches the foreground shell through this hook so it has the same
// effect as the local mode command.
static bool nhModeHook(unsigned v,NHP4::Reply &out){
 if(v<1||v>26)return false;
 if(mode==13&&v!=13&&bleReady&&!nhNexusOwnsRadio())ble_gap_disc_cancel();
 mode=v;selecting=false;
 out.add("%s selected | %s\n",modes[v-1],modeInfo(v));
 if(!strcmp(modeInfo(v),"Pending"))out.add("UNSUPPORTED: no P4 backend for this mode yet.\n");
 return true;
}

static void execute(String cmd,bool fromUSB=false){
 cmd.replace('\t',' ');
 cmd.trim(); if(!cmd.length()){serialPrompt();return;}
 int space=cmd.indexOf(' '); String verb=space<0?cmd:cmd.substring(0,space); verb.toLowerCase();
 String args=space<0?String(""):cmd.substring(space+1); args.trim();
 if(verb.startsWith("ls-")) {args=verb.substring(2)+" "+args;args.trim();verb="ls";}
 if(verb=="conncect") verb="connect";
 const std::string key(verb.c_str());
 verb=aliasManager.expand(key).c_str();
 const String previous=history;
 // Never echo or store connection arguments, even when entered in the wrong mode.
 history=(verb=="connect"||verb=="setup"||verb=="password"||verb=="pass"||verb=="psk"||verb=="passwd")?verb:cmd;
 recall.add(history.c_str());
 append(String(modes[mode-1])+"> "+history+"\n",!fromUSB);
 String modeOutput;
 String lower=verb+(args.length()?String(" ")+args:String(""));
 if(!selecting && nexusDispatch(verb,args)){}
 else if(!selecting && nhPortCommand(verb,args,modeOutput)){append(modeOutput);if(verb=="nh"&&args.equalsIgnoreCase("netinfo"))append(nhNexusLinkStatus());}
 else if(verb=="setup" && !selecting && (mode==14 || mode==26)){
     if(args.length()) append("Use setup alone, then enter details on the touchscreen.\n");
     else if(!wifiCanChangeProfile()) append("Wait for scan or disconnect with d first.\n");
     else if(serialbuf.length() || lv_textarea_get_text(in)[0]) append("Clear pending input first.\n");
     else {
         entry=Entry::Name;
         used=0;
         lastKey=millis();
         credentialKeys=true;
         nh_shell_open_terminal();
         layout(true);
         lv_label_set_text(prompt,"SSID>");
         append("[Wi-Fi] Enter network name on the on-screen or USB keyboard. Empty ENTER cancels.\n");
         return;
     }
 }
 else if(verb=="clear"||verb=="cls"){logbuf="";lv_textarea_set_text(out,"");serialText("\033[2J\033[H");serialAtLineStart=true;}
 else if(verb=="dictionary"||verb=="dict"||verb=="alias"||verb=="aliases")dictionary(args);
 else if(verb=="list"||verb=="ls")listModes(args);
 else if(verb=="manual"||verb=="man")manualPage();
 else if(verb=="help"||verb=="?"){
     int n=args.length()?modeNumber(args):mode;
     if(n) helpPage(n);
     else append("Usage: help [mode number or name]\n");
 }
 else if(verb=="version"||verb=="ver")append(String(releaseName)+"\n");
 else if(verb=="info" || verb=="sysinfo"){
     String details=String(releaseName)+" | "+ESP.getChipModel()+"\n";
     details+="CPU "+String(ESP.getCpuFreqMHz())+" MHz | uptime "+String(millis()/1000)+" s\n";
     details+="Flash "+String(ESP.getFlashChipSize()/1024)+" KiB | app "+String(ESP.getSketchSize()/1024)+" KiB\n";
     details+="Heap free "+String(ESP.getFreeHeap())+" B | minimum "+String(ESP.getMinFreeHeap())+" B\n";
     details+="PSRAM free "+String(ESP.getFreePsram()/1024)+" KiB\n";
     append(details);
 }
 else if(verb=="diag"||verb=="diagnostics"){
     wifiStationCommand(verb,args,modeOutput);
     append(modeOutput);
 }
 else if(verb=="about")append(String(releaseName)+"\n"
     "Night Heron | WEXP-32 | Guition JC4880P443C_I_W\n"
     "Based on geo-tp ESP32-Bit-Pirate v1.9\n"
     "P4 touchscreen and USB console | C6 Wi-Fi and BLE\n"
     "PULSE is the watch filter. C5 TCP and Pi SSH pending.\n");
 else if(verb=="mode"&&!args.length()){selecting=true;menu();}
 else if(verb=="exit"){if(mode==13&&bleReady&&!nhNexusOwnsRadio())ble_gap_disc_cancel();mode=1;selecting=false;}
 else if(verb=="mode"||selecting){
     int v=modeNumber(verb=="mode"?args:verb);
     if(v){
         if(mode==13&&v!=13&&bleReady&&!nhNexusOwnsRadio())ble_gap_disc_cancel();
         mode=v;selecting=false;
         append(String(modes[v-1])+" selected | "+modeInfo(v)+"\n");
     }else append("Enter a mode number 1-26 or name. x cancels.\n");
 }
 else if(verb=="history")append(previous+"\n");
 else if(verb=="ping")append("PONG LOCAL P4\n");
 else if(mode==12&&verb=="status")append("[USB] P4 USB-Serial/JTAG console, 115200 baud.\n");
 else if(mode==13&&bleCommand(lower)){}
 else if((mode==14||mode==26)&&(verb=="connect"||verb=="scan")&&(nhNexusOwnsRadio()||nexusStartPending.length()))append("[Wi-Fi] NEXUS owns the radio. Stop NEXUS first.\n");
 else if((mode==14||(mode==26&&verb!="status"))&&wifiStationCommand(verb,args,modeOutput)){append(modeOutput);}
 else if(verb=="status")append(String("P4 terminal ACTIVE\nC6 BLE initialized=")+(bleStarted?"YES":"NO")+" ready="+(bleReady?"YES":"NO")+"\n"+wifiStationStatus()+"C5 TCP / Pi SSH: pending\n");
 else if(verb=="scan"||verb=="ble")append("For BLE: m 13, i, wait for READY, then scan 15 or scan pulse 15. For Wi-Fi: m 14, then scan.\n");
 else if(verb=="password"||verb=="pass"||verb=="psk"||verb=="passwd")append("Passwords are not commands. Use setup, then the on-screen or USB keyboard.\n");
 else append("UNAVAILABLE: command handler not integrated.\n");
 const String screenPrompt = selecting ? String("Mode #>") : String(modes[mode - 1]) + ">";
 lv_label_set_text(prompt, screenPrompt.c_str());
 serialPrompt();
 if(!fromUSB)serialText(displayInput());
}
static void submit(){String s=lv_textarea_get_text(in);lv_textarea_set_text(in,"");execute(s);}
static void style(lv_obj_t *o){lv_obj_set_style_bg_color(o,lv_color_hex(0x020906),0);lv_obj_set_style_text_color(o,lv_color_hex(0x36ff98),0);lv_obj_set_style_border_color(o,lv_color_hex(0x31885b),0);lv_obj_set_style_text_font(o,&lv_font_unscii_16,0);lv_obj_set_style_radius(o,3,0);}
// UPLINK A1: the original LVGL editor and submit() remain the only
// touchscreen command path. No transport, listener or pairing enrollment
// is installed by this patch. Idle terminal and Home retain their layout.
static lv_obj_t *uplinkButton=nullptr;
static bool uplinkTogglePreempted=false;
static uint64_t uplinkPressedOffer=0;
static bool uplinkPressedIdle=false;
static NHUplink::PairingArm uplinkArm;
static void uplinkLabel(const char *label) {
    if (!uplinkButton) return;
    lv_obj_t *text=lv_obj_get_child(uplinkButton,0);
    if (strcmp(lv_label_get_text(text),label)!=0) lv_label_set_text(text,label);
    lv_obj_clear_flag(uplinkButton,LV_OBJ_FLAG_HIDDEN);
}
class P4UplinkEditor final : public NHUplink::Editor {
    bool priorKeyboard_=false;
public:
    bool available() const override {
        return in && kb && out && nh_shell_is_terminal() && entry==Entry::None &&
               !serialbuf.length() && !serialOverflow && !Serial.available();
    }
    bool snapshot(char *text,size_t cap,size_t &cursor) const override {
        if (!in || entry!=Entry::None) return false;
        const char *current=lv_textarea_get_text(in);
        size_t n=strlen(current);
        if (n>=cap) return false;
        memcpy(text,current,n+1);
        cursor=lv_textarea_get_cursor_pos(in);
        return cursor<=n;
    }
    void edit(const NHLink::Event &event) override {
        using NHLink::Kind;
        switch(event.kind) {
        case Kind::Text: lv_textarea_add_char(in,event.text); break;
        case Kind::Backspace: lv_textarea_del_char(in); break;
        case Kind::Left: lv_textarea_cursor_left(in); break;
        case Kind::Right: lv_textarea_cursor_right(in); break;
        case Kind::Escape: lv_textarea_set_text(in,""); break;
        default: break; // Enter is the native submit callback below.
        }
    }
    void submit() override { ::submit(); }
    void beginRemote() override {
        priorKeyboard_=visible;
        layout(false);
    }
    void endRemote(bool clearOwnedDraft) override {
        // A dispatched setup command may have started local-only entry.
        // Do not touch the credential field or its visible keyboard.
        if (entry!=Entry::None) return;
        if (clearOwnedDraft && in) lv_textarea_set_text(in,"");
        if (nh_shell_is_terminal()) layout(priorKeyboard_);
        else visible=priorKeyboard_; // Home already hid the terminal widgets.
    }
    void present(NHLink::SessionState state,uint32_t comparison) override {
        if (!uplinkButton) return;
        if (!nh_shell_is_terminal() || !available()) {
            lv_obj_add_flag(uplinkButton,LV_OBJ_FLAG_HIDDEN);
            return;
        }
        if (state==NHLink::SessionState::Idle) {
            uplinkLabel(uplinkArm.armed(millis()) ? "ARMED / CANCEL" : "PAIR ADV");
            return;
        }
        if (state!=NHLink::SessionState::Pending && state!=NHLink::SessionState::Active) {
            lv_obj_add_flag(uplinkButton,LV_OBJ_FLAG_HIDDEN);
            return;
        }
        char label[32];
        if (state==NHLink::SessionState::Pending)
            snprintf(label,sizeof label,"PAIR %06lu",static_cast<unsigned long>(comparison));
        else snprintf(label,sizeof label,"ADV / STOP");
        uplinkLabel(label);
    }
};
static P4UplinkEditor uplinkEditor;
static NHUplink::Keyboard uplink(uplinkEditor);
static bool uplinkBusy() { return uplink.state()!=NHLink::SessionState::Idle; }
static void uplinkLocalAction() {
    // A remote, authorized view change keeps the control session and the
    // transport; only the editor is released. Genuine local input still wins
    // and cancels everything below.
    if (uplinkTransition.active) { uplink.transition(); return; }
    nhUplinkServerCancel(); uplinkArm.cancel(); uplink.localAction();
}
static void refreshUplinkIdleControl() {
    if (!uplinkButton) return;
    if (!nhUplinkServerAvailable() || !uplinkEditor.available()) {
        uplinkArm.cancel();
        lv_obj_add_flag(uplinkButton,LV_OBJ_FLAG_HIDDEN);
    } else if (uplink.state()==NHLink::SessionState::Idle) {
        uplinkLabel(uplinkArm.armed(millis()) ? "ARMED / CANCEL" : "PAIR ADV");
    }
}
bool nhUplinkPairingArmed() {
    return nhUplinkServerAvailable() && uplinkButton && uplinkEditor.available() &&
           uplink.state()==NHLink::SessionState::Idle && uplinkArm.armed(millis());
}
bool nhUplinkOfferVerified(uint64_t session,uint32_t comparison) {
    if (!nhUplinkPairingArmed() || !uplinkArm.consume(millis())) return false;
    const bool accepted=uplink.offerVerified(session,comparison,millis());
    if (!accepted) refreshUplinkIdleControl();
    return accepted;
}
NHLink::InputResult nhUplinkReceiveVerified(uint64_t session,const uint8_t *frame,size_t length) {
    return uplink.receiveVerified(session,frame,length,millis());
}
bool nhUplinkHeartbeatVerified(uint64_t session) {
    return uplink.heartbeatVerified(session,millis());
}
void nhUplinkDisconnect(uint64_t session) { uplink.disconnect(session); }
void nhUplinkTransportFault(uint64_t session) { uplink.transportFault(session); }
NHLink::SessionState nhUplinkState() { return uplink.state(); }
uint64_t nhUplinkSession() { return uplink.session(); }
// Remote navigation and bounded mirror. Both are foreground-only and reuse
// the existing module surface, terminal and dispatcher; nothing here adds a
// parser, widget, task or network path.
static NHUplink::Nav uplinkNav;
static NHUplink::Mirror uplinkMirror;
static uint64_t uplinkMirrorSession=0;
// Consent, cached rows and dirty state belong to exactly one authenticated
// session. Any boundary - fault, disconnect, cancellation, or a different
// session id - drops all of it, so a new session cannot inherit authorization
// or be shown the previous session's output.
static void uplinkMirrorBoundary(){
    const uint64_t session=nhUplinkSession();
    const bool active=nhUplinkState()==NHLink::SessionState::Active;
    if(active&&session==uplinkMirrorSession)return;
    uplinkMirrorSession=active?session:0;
    uplinkMirror.reset();
    nhUplinkServerRevokeDisplay();
}
static void uplinkMirrorStatus(){
    char text[NHLink::MirrorText+1];
    const unsigned focus=uplinkNav.focus();
    const unsigned count=nh_shell_card_count();
    snprintf(text,sizeof text,"MODULE %02u %s",focus+1,
             focus<count?nh_shell_card_id(focus):"");
    uplinkMirror.setStatus(text,strlen(text));
}
bool nhUplinkNavVerified(uint64_t session,NHLink::NavAction action){
    if(session!=nhUplinkSession()||nhUplinkState()!=NHLink::SessionState::Active)
        return false;
    unsigned opened=0;
    const NHUplink::NavEffect effect=uplinkNav.apply(action,opened);
    switch(effect) {
    case NHUplink::NavEffect::None: return false;
    case NHUplink::NavEffect::Focus:
        uplinkMirrorStatus(); return true;
    case NHUplink::NavEffect::MirrorOn: {
        // A fresh explicit opt-in starts from a cleared mirror and publishes a
        // full snapshot, so no stale row from an earlier session can survive.
        nhUplinkServerRevokeDisplay();
        uplinkMirrorSession=session;
        uplinkMirror.authorize(true);
        uplinkMirrorStatus();
        NHLink::Display clear{};
        clear.op=NHLink::DisplayOp::Clear;
        nhUplinkServerPushDisplay(clear);
        const char* text=out?lv_textarea_get_text(out):nullptr;
        uplinkMirror.capture(text?text:"", text?strlen(text):0);
        NHLink::Display row{};
        while(uplinkMirror.take(row))nhUplinkServerPushDisplay(row);
        return true;
    }
    case NHUplink::NavEffect::MirrorOff:
        uplinkMirror.authorize(false);
        nhUplinkServerRevokeDisplay();
        return true;
    case NHUplink::NavEffect::Open:
    case NHUplink::NavEffect::Home:
    case NHUplink::NavEffect::Terminal: {
        // Remote view changes release the editor but keep the authenticated
        // session, so navigation continues without tearing down the transport.
        const NHUplink::RemoteTransition::Scope transition(uplinkTransition);
        if(effect==NHUplink::NavEffect::Home)nh_shell_show_home();
        else if(effect==NHUplink::NavEffect::Terminal)nh_shell_open_terminal();
        else if(opened==0)nh_shell_open_terminal();
        else nhPanelOpen(opened);
        return true;
    }
    }
    return false;
}
static void uplinkMirrorTick(){
    uplinkMirrorBoundary();
    if(!uplinkMirror.authorized())return;
    if(nhUplinkState()!=NHLink::SessionState::Active)return;
    static uint32_t at=0;
    const uint32_t now=millis();
    if(uint32_t(now-at)<150)return;
    at=now;
    const char* text=out?lv_textarea_get_text(out):nullptr;
    uplinkMirror.capture(text?text:"", text?strlen(text):0);
    NHLink::Display row{};
    for(unsigned i=0;i<NHLink::MirrorRows;++i){
        if(!uplinkMirror.take(row))break;
        nhUplinkServerPushDisplay(row);
    }
}
static void installUplinkControl(lv_obj_t *screen) {
    // Existing title is left, HOME is x=560, KYBD x=674. The pairing
    // control is terminal-only; the original Home shell is untouched.
    uplinkButton=lv_btn_create(screen);
    style(uplinkButton);
    lv_obj_set_pos(uplinkButton,350,2);
    lv_obj_set_size(uplinkButton,198,30);
    auto label=lv_label_create(uplinkButton);
    lv_label_set_text(label,"PAIR");
    lv_obj_center(label);
    lv_obj_add_flag(uplinkButton,LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(uplinkButton,[](lv_event_t*) {
        uplinkPressedIdle=uplink.state()==NHLink::SessionState::Idle;
        uplinkPressedOffer=uplink.state()==NHLink::SessionState::Pending ? uplink.session() : 0;
        if (uplink.state()==NHLink::SessionState::Active) uplinkLocalAction();
    },LV_EVENT_PRESSED,nullptr);
    lv_obj_add_event_cb(uplinkButton,[](lv_event_t*) {
        const uint64_t pressed=uplinkPressedOffer;
        const bool idlePressed=uplinkPressedIdle;
        uplinkPressedOffer=0;
        uplinkPressedIdle=false;
        if (idlePressed && uplink.state()==NHLink::SessionState::Idle && uplinkEditor.available()) {
            if (uplinkArm.armed(millis())) { nhUplinkServerCancel(); uplinkArm.cancel(); }
            else uplinkArm.armLocal(millis());
            refreshUplinkIdleControl();
            return;
        }
        // A press started on an expired/changed offer cannot approve another.
        if (pressed && uplink.state()==NHLink::SessionState::Pending &&
            pressed==uplink.session()) uplink.approveLocal(pressed,millis());
    },LV_EVENT_CLICKED,nullptr);
}
static bool shift=false,sym=false;
static lv_obj_t *keyLabels[40];
static const char *normal="123456789 qwertyuiopasdfghjkl0zxcvbnm,./";
static const char *symbols="!@#$%^&*( -_=+[]{}|\\:;'\"<>?/~`)xcvbnm,./";
static void refreshKeys(){for(int i=0;i<40;i++){if(i==9)continue;char c=(sym?symbols:normal)[i];char text[2]={char(shift?toupper(c):c),0};lv_label_set_text(keyLabels[i],text);}}
static void keyevent(lv_event_t *e){
    uplinkLocalAction();
    int id=(intptr_t)lv_event_get_user_data(e);
    if(entry!=Entry::None && id!=40 && id!=41) {
        char c=id==43?' ':id<40?(sym?symbols:normal)[id]:0;
        profileKey(id,shift?toupper(c):c);
        shift=false;
        refreshKeys();
        return;
    }
    if(id==9)lv_textarea_del_char(in);else if(id==40){shift=!shift;refreshKeys();}else if(id==41){sym=!sym;refreshKeys();}else if(id==42)lv_textarea_add_char(in,'\t');else if(id==43)lv_textarea_add_char(in,' ');else if(id==44)lv_textarea_cursor_left(in);else if(id==45)lv_textarea_cursor_right(in);else if(id==46)submit();else{char c=(sym?symbols:normal)[id];lv_textarea_add_char(in,shift?toupper(c):c);shift=false;refreshKeys();}}
static void key(int id,int x,int y,int w,int h,const char *name){auto b=lv_btn_create(kb);style(b);lv_obj_set_style_bg_color(b,lv_color_hex(0x103322),0);lv_obj_set_style_border_width(b,1,0);lv_obj_set_style_bg_color(b,lv_color_hex(0x286344),LV_STATE_PRESSED);lv_obj_set_pos(b,x,y);lv_obj_set_size(b,w,h);auto l=lv_label_create(b);lv_label_set_text(l,name);lv_obj_center(l);if(id<40)keyLabels[id]=l;lv_obj_add_event_cb(b,keyevent,LV_EVENT_CLICKED,(void*)(intptr_t)id);}
static void keyboard(lv_obj_t *s){kb=lv_obj_create(s);style(kb);lv_obj_set_style_pad_all(kb,0,0);lv_obj_set_style_border_width(kb,0,0);lv_obj_clear_flag(kb,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_pos(kb,5,282);lv_obj_set_size(kb,790,195);for(int i=0;i<40;i++){int row=i/10,col=i%10;char t[2]={normal[i],0};key(i,col*(row==3?63:79),row*39,row==3?60:76,36,i==9?"DEL":t);}key(40,0,156,88,36,"SHIFT");key(41,91,156,72,36,"SYM");key(42,166,156,72,36,"TAB");key(43,241,156,236,36,"SPACE");key(44,480,156,72,36,"<");key(45,555,156,72,36,">");key(46,633,117,154,75,"ENTER");}
void setup(){
    nhUplinkServerBegin();
    for(auto &a:aliases) aliasManager.add(a[0],a[1]);
    Serial.begin(115200);
    wifiLoadProfile();
    nhNexusLoad();
    nexusBootPending=nhNexusAutoWanted();
    if(nexusBootPending)wifiStationCancelBootJoin();
    nhPortBegin();
    nhPortSetModeHook(nhModeHook);
    Serial.printf("[diag %lu ms] wEXP-32 R01.6.7 diagnostic boot reset_reason=%d\r\n",
                  millis(), static_cast<int>(esp_reset_reason()));
    if(board_p4_display_init()!=ESP_OK)return;if(!lvgl_glue_start(false))return;lv_obj_t *s=lv_scr_act();style(s);lv_obj_clear_flag(s,LV_OBJ_FLAG_SCROLLABLE);auto title=lv_label_create(s);style(title);lv_label_set_text(title,"wEXP-32   R01.6.7");lv_obj_set_pos(title,10,8);toggle=lv_btn_create(s);style(toggle);lv_obj_set_size(toggle,120,30);lv_obj_set_pos(toggle,674,2);auto t=lv_label_create(toggle);lv_obj_center(t);lv_obj_add_event_cb(toggle,[](lv_event_t*){uplinkTogglePreempted=uplinkBusy();if(uplinkTogglePreempted)uplinkLocalAction();},LV_EVENT_PRESSED,nullptr);lv_obj_add_event_cb(toggle,[](lv_event_t*){const bool takeLocal=uplinkTogglePreempted||uplinkBusy();uplinkTogglePreempted=false;uplinkLocalAction();layout(takeLocal?true:!visible);},LV_EVENT_CLICKED,nullptr);out=lv_textarea_create(s);style(out);lv_obj_set_pos(out,5,34);lv_obj_set_width(out,790);lv_obj_clear_flag(out,LV_OBJ_FLAG_CLICK_FOCUSABLE);lv_obj_set_style_opa(out,LV_OPA_TRANSP,LV_PART_CURSOR);prompt=lv_label_create(s);style(prompt);lv_obj_set_x(prompt,8);lv_label_set_text(prompt,"HIZ>");in=lv_textarea_create(s);style(in);lv_textarea_set_one_line(in,true);lv_obj_set_size(in,680,36);lv_obj_set_x(in,114);lv_obj_set_style_anim_time(in,800,LV_PART_CURSOR);lv_obj_add_event_cb(in,[](lv_event_t*){uplinkLocalAction();},LV_EVENT_PRESSED,nullptr);lv_obj_add_event_cb(in,[](lv_event_t*){uplinkLocalAction();layout(true);},LV_EVENT_CLICKED,nullptr);keyboard(s);layout(false);append("wEXP-32\nFork of geo-tp ESP32-Bit-Pirate v1.9 (MIT)\n\nP4 / C6 - Remote C5 - Remote Pi\nls -Al | help | manual | alias | about\nTouch the input field to type.\n\n");
    nh_shell_install(s, title, toggle, out, prompt, in, kb, nh_layout);
    nhPanelInstall(s, [](const char *command){uplinkLocalAction();execute(String(command));});
    installUplinkControl(s);
    refreshUplinkIdleControl();
    serialPrompt();}
void loop(){if(!out){delay(100);return;}lvgl_glue_handler();
    // Physical and USB input win before remote events are drained. Being off
    // the terminal view is not a local action: a remote view change released the
    // editor already, and cancelling here would end the session that authorized
    // the navigation. Local navigation still cancels through nh_layout().
    if(NHUplink::localOverride(Serial.available()!=0,entry!=Entry::None)) uplinkLocalAction();
    refreshUplinkIdleControl();
    nhPanelTick();
    static uint32_t nhPollAt=0;
    if(uint32_t(millis()-nhPollAt)>=250){nhPollAt=millis();nhPortTick(bleReady&&ble_gap_disc_active());}
    if(entry!=Entry::None) {
        if(!nh_shell_is_terminal()) finishEntry("[Wi-Fi] Setup canceled.\n");
        else {
            if(kb && lv_obj_has_flag(kb,LV_OBJ_FLAG_HIDDEN)) layout(true);
            if(millis()-lastKey>120000) finishEntry("[Wi-Fi] Setup expired.\n");
            for(int n=0;n<128 && entry!=Entry::None && Serial.available();++n) {
                int c=Serial.read();
                if(c==3){finishEntry("[Wi-Fi] Setup canceled.\n");break;}
                if(c=='\n' && serialCR){serialCR=false;continue;}
                serialCR=(c=='\r');
                if(c=='\r'||c=='\n') profileKey(46,0);
                else if(c==8||c==127){profileKey(9,0);serialText("\b \b");}
                else if(c>=32 && c<=126){
                    const bool secret=entry==Entry::Secret;
                    profileKey(-1,(char)c);
                    serialText(secret?"*":String((char)c));
                }
            }
        }
        nhUplinkServerPump();
        return;
    }
    if(nexusBootPending&&millis()>=1500){
        nexusBootPending=false;
        if(nhNexusArmBoot())nexusStart("START");
        else append("[NEXUS] Boot guard unavailable; auto-connect withheld\n");
    }
    if(nexusStartPending.length()){
        if(bleReady){String result;nhNexusCommand(nexusStartPending,result);nexusStartPending="";append(result);}
        else if(uint32_t(millis()-nexusStartAt)>=15000){nexusStartPending="";append("[NEXUS] BLE host sync timeout\n");}
    }
    String nexusUpdate=nhNexusUpdate();
    if(nexusUpdate.length())append(nexusUpdate);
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
    if (receivedUpdate) { serialPrompt(); serialText(displayInput()); }
    for(int budget=0;entry==Entry::None && budget<128 && Serial.available();++budget){
        int c=Serial.read();
        static int escape=0;
        if(c=='\n' && serialCR){serialCR=false;continue;}
        serialCR=(c=='\r');
        if(c=='\r'||c=='\n'){
            escape=0;
            serialText("\n");
            String submitted=serialbuf;
            serialbuf="";
            if(serialOverflow){append("ERROR: command too long\n");serialPrompt();}
            else execute(submitted,true);
            serialOverflow=false;
        }else if(c==3||c==21){
            escape=0; serialbuf="";serialOverflow=false;
            recall.reset();selecting=false;
            lv_label_set_text(prompt,(String(modes[mode-1])+">").c_str());
            serialText("\n");serialPrompt();
        }else if(serialOverflow) continue;
        else if(c==27) escape=1;
        else if(escape){
            if(escape==1){escape=(c=='['||c=='O')?2:0;continue;}
            if(c<64||c>126) continue;
            escape=0;
            if((c=='A'||c=='B') && recall.size()){
                serialbuf=(c=='A'?recall.up():recall.down()).c_str();
                serialText("\r\033[2K");serialAtLineStart=true;
                serialPrompt();serialText(displayInput());
            }
        }else if(c==8||c==127){
            if(serialbuf.length()){serialbuf.remove(serialbuf.length()-1);serialText("\b \b");}
        }else if(c==9||(c>=32&&c<=126)){
            if(serialbuf.length()<512){
                serialbuf+=(char)(c==9?' ':c);
                serialText(displayInput().substring(serialbuf.length()-1));
            }else serialOverflow=true;
        }
    }
    nhUplinkServerPump();
    nhUplinkServerBeforeDrain();
    uplink.tick(millis());
    uplinkMirrorTick();
    delay(5);
}
