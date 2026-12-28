// SPDX-License-Identifier: MIT
#include "NhPanel.h"
#include "NexusBle.h"
#include "../NhShell.h"

namespace {
struct Action { const char *label; const char *command; };
struct View {
    const char *title, *subtitle, *mode, *initial;
    uint32_t accent;
    const Action *actions; unsigned count;
};
static constexpr Action ble[]={
    {"INIT","init"},{"STATUS","status"},{"SCAN 15s","scan 15"},
    {"PULSE 15s","scan pulse 15"},{"STOP","stop"}
};
static constexpr Action wifi[]={
    {"STATUS","status"},{"SCAN","scan"},{"NETWORKS","nets"},
    {"CONNECT","connect"},{"STOP","stop"},{"SETUP","@setup"},
    {"DIAG","diag"},{"PROFILE","profile"}
};
static constexpr Action radio[]={
    {"MESH CAPS","NH MESH CAPS"},{"MESH STATUS","NH MESH STATUS"},
    {"ZB DEVICES","NH MESH ZB DEVICES"},{"TH NEIGHB.","NH MESH TH NEIGHBORS"},
    {"C5 RESULT","NH C5 RESULT"},{"C5 CANCEL","NH C5 CANCEL"}
};
static constexpr Action network[]={
    {"NETINFO","NH NETINFO"},{"C5 LINK","NH C5 LINK"},{"C5 PING","NH C5 PING"},
    {"C5 STATUS","NH C5 STATUS"},{"C5 RESULT","NH C5 RESULT"},{"C5 CANCEL","NH C5 CANCEL"},
    {"4CAST","NH 4CAST STATUS"},{"C5 HELP","NH HELP"},
    {"PAIR","@link"},{"STOP NX","NH NEXUS STOP"},{"AUTO ON","@auto"},{"NX STATUS","NH NEXUS NEXUS_STATUS"}
};
static constexpr Action system[]={
    {"SYSTEM","NH SYSTEM"},{"MEMORY","NH MEMORY"},{"HEALTH","NH HEALTH"},
    {"POWER","NH POWER"},{"UPTIME","NH UPTIME"},{"CAPS","NH CAPS"},
    {"EV SNAP","LAB EVIDENCE SNAPSHOT"},{"EV PAGE 1","LAB EVIDENCE PAGE 1"},
    {"EV STATUS","LAB EVIDENCE STATUS"},{"CHRONOS","NH CHRONOS"},
    {"EV EXPORT","LAB EVIDENCE EXPORT"}
};
template<size_t N> constexpr unsigned countof(const Action (&)[N]) {return N;}
static constexpr View views[]={
    {"BLE","C6 / Mode 13 - explicit discovery only","mode 13","status",0xf85cdd,ble,countof(ble)},
    {"WIFI","C6 / local station - secure setup stays in Terminal","mode 14","status",0x62f5ff,wifi,countof(wifi)},
    {"RADIO","C5 mesh inventory - no local LoRa or GNSS driver","mode 1","NH C5 LINK",0xffcf57,radio,countof(radio)},
    {"NETWORK","NEXUS via Bluetooth / C5 via gateway or TCP","mode 1","NH NETINFO",0xb888ff,network,countof(network)},
    {"SYSTEM","P4 diagnostics / ADV evidence journal (volatile)","mode 1","NH HEALTH",0x79ff9a,system,countof(system)}
};
static_assert(sizeof(views)/sizeof(views[0])==5,"shell card mapping");

lv_obj_t *root=nullptr,*output=nullptr;
lv_obj_t *linkLabel=nullptr,*autoLabel=nullptr;
lv_obj_t *pairBox=nullptr,*pairNumber=nullptr;
uint32_t shownPrompt=0,answeredPrompt=0,pressedPrompt=0;
NhPanelDispatch send=nullptr;
String panelLog;
bool opened=false,dirty=false;
uint32_t lastPaint=0;
uint32_t accent=0x79ff9a;

void styleButton(lv_obj_t *b) {
    lv_obj_set_style_bg_color(b,lv_color_hex(0x100b20),0);
    lv_obj_set_style_border_color(b,lv_color_hex(accent),0);
    lv_obj_set_style_border_width(b,1,0);
    lv_obj_set_style_radius(b,8,0);
    lv_obj_set_style_bg_color(b,lv_color_hex(0x173629),LV_STATE_PRESSED);
    lv_obj_set_style_text_color(b,lv_color_hex(0xe0ffff),0);
}
lv_obj_t *label(const char *text,int x,int y,const lv_font_t *font,uint32_t color) {
    auto *l=lv_label_create(root);
    lv_obj_set_style_text_color(l,lv_color_hex(color),0);
    lv_obj_set_style_text_font(l,font,0);
    lv_label_set_text(l,text);
    lv_obj_set_pos(l,x,y);
    return l;
}
void closePanel(bool home) {
    if(!opened)return;
    nhPanelDeactivate();
    if(home)nh_shell_show_home();else nh_shell_open_terminal();
}
void onHome(lv_event_t *) {closePanel(true);}
void onTerminal(lv_event_t *) {closePanel(false);}
void onAction(lv_event_t *e) {
    const auto *action=static_cast<const Action *>(lv_event_get_user_data(e));
    if(!action||!opened||!send)return;
    if(!strcmp(action->command,"@link")){
        send(nhNexusOwnsRadio()?"NH NEXUS LINK":nhNexusEnrolled()?"NH NEXUS START":"NH NEXUS ENROLL");
        return;
    }
    if(!strcmp(action->command,"@auto")){
        send(nhNexusAutoWanted()?"NH NEXUS AUTO OFF":"NH NEXUS AUTO ON");
        return;
    }
    if(!strcmp(action->command,"@setup")) {
        // Existing Wi-Fi credential entry must remain on the trusted local
        // Terminal path rather than a new textbox or the panel panelLog.
        closePanel(false);send("setup");return;
    }
    send(action->command);
}
void button(const char *title,int x,int y,int w,lv_event_cb_t handler,void *data=nullptr) {
    auto *b=lv_btn_create(root);
    styleButton(b);
    lv_obj_set_pos(b,x,y);lv_obj_set_size(b,w,38);
    auto *l=lv_label_create(b);
    lv_obj_set_style_text_font(l,&lv_font_montserrat_14,0);
    lv_label_set_text(l,title);lv_obj_center(l);
    if(data){
        const auto *a=static_cast<const Action *>(data);
        if(!strcmp(a->command,"@link"))linkLabel=l;
        if(!strcmp(a->command,"@auto"))autoLabel=l;
    }
    lv_obj_add_event_cb(b,handler,LV_EVENT_CLICKED,data);
}
}

static void onComparison(lv_event_t *event){
    if(lv_event_get_code(event)==LV_EVENT_PRESSED){pressedPrompt=shownPrompt;return;}
    if(!shownPrompt||pressedPrompt!=shownPrompt)return;
    pressedPrompt=0;
    if(nhNexusAnswer(shownPrompt,lv_event_get_user_data(event)!=nullptr)){
        answeredPrompt=shownPrompt;
        shownPrompt=0;
        lv_obj_add_flag(pairBox,LV_OBJ_FLAG_HIDDEN);
    }
}
static void updateComparison(){
    uint32_t digits=0;
    const auto id=nhNexusPrompt(digits);
    if(!id||id==answeredPrompt){
        if(shownPrompt)lv_obj_add_flag(pairBox,LV_OBJ_FLAG_HIDDEN);
        shownPrompt=0;
        return;
    }
    if(id==shownPrompt)return;
    if(!pairBox){
        pairBox=lv_obj_create(lv_layer_top());
        lv_obj_set_size(pairBox,800,480);
        lv_obj_center(pairBox);
        lv_obj_clear_flag(pairBox,LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(pairBox,lv_color_hex(0x090515),0);
        lv_obj_set_style_bg_opa(pairBox,LV_OPA_COVER,0);
        auto *title=lv_label_create(pairBox);
        lv_label_set_text(title,"Pair with NEXUS");
        lv_obj_set_style_text_font(title,&lv_font_montserrat_26,0);
        lv_obj_set_style_text_color(title,lv_color_hex(0x6af4ff),0);
        lv_obj_align(title,LV_ALIGN_CENTER,0,-146);
        pairNumber=lv_label_create(pairBox);
        lv_obj_set_style_text_font(pairNumber,&lv_font_montserrat_40,0);
        lv_obj_set_style_text_color(pairNumber,lv_color_hex(0x79ff9a),0);
        auto *hint=lv_label_create(pairBox);
        lv_obj_set_style_text_color(hint,lv_color_hex(0xe0ffff),0);
        lv_obj_set_style_text_font(hint,&lv_font_montserrat_16,0);
        lv_label_set_text(hint,"Confirm only if the Orange Pi shows the same six digits.");
        lv_obj_align(hint,LV_ALIGN_CENTER,0,18);
        for(int i=0;i<2;++i){
            auto *b=lv_btn_create(pairBox);styleButton(b);
            lv_obj_set_size(b,210,60);lv_obj_align(b,LV_ALIGN_CENTER,i?120:-120,112);
            auto *t=lv_label_create(b);lv_label_set_text(t,i?"NUMBERS MATCH":"REJECT");lv_obj_center(t);
            lv_obj_add_event_cb(b,onComparison,LV_EVENT_PRESSED,nullptr);
            lv_obj_add_event_cb(b,onComparison,LV_EVENT_CLICKED,i?pairBox:nullptr);
        }
    }
    char displayed[8];snprintf(displayed,sizeof displayed,"%06lu",(unsigned long)digits);
    lv_label_set_text(pairNumber,displayed);lv_obj_align(pairNumber,LV_ALIGN_CENTER,0,-60);
    shownPrompt=id;lv_obj_clear_flag(pairBox,LV_OBJ_FLAG_HIDDEN);
}
void nhPanelInstall(lv_obj_t *screen,NhPanelDispatch dispatch) {
    if(root||!screen||!dispatch)return;
    send=dispatch;
    root=lv_obj_create(screen);
    lv_obj_set_size(root,800,480);lv_obj_set_pos(root,0,0);
    lv_obj_set_style_bg_color(root,lv_color_hex(0x090515),0);
    lv_obj_set_style_bg_opa(root,LV_OPA_COVER,0);
    lv_obj_set_style_border_width(root,0,0);
    lv_obj_set_style_radius(root,0,0);
    lv_obj_set_style_pad_all(root,0,0);
    lv_obj_clear_flag(root,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(root,LV_OBJ_FLAG_HIDDEN);
}
bool nhPanelOpen(unsigned index) {
    if(!root||!send||index<1||index>5)return false;
    const View &v=views[index-1];
    // Reuse the original terminal lifecycle, then cover it with a separate
    // instrument view. This preserves the Home renderer and keyboard state.
    nh_shell_open_terminal();
    linkLabel=autoLabel=nullptr;
    lv_obj_clean(root);
    output=nullptr;accent=v.accent;panelLog="";dirty=false;opened=true;
    lv_obj_clear_flag(root,LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(root);
    label(v.title,18,10,&lv_font_montserrat_26,accent);
    label(v.subtitle,20,48,&lv_font_montserrat_14,0x83ad93);
    button("TERMINAL",548,10,112,onTerminal);
    button("HOME",670,10,112,onHome);
    for(unsigned i=0;i<v.count;++i)
        button(v.actions[i].label,16+(i%6)*128,78+(i/6)*46,120,onAction,
               const_cast<Action *>(&v.actions[i]));
    output=lv_textarea_create(root);
    lv_obj_set_pos(output,16,176);lv_obj_set_size(output,768,286);
    lv_obj_set_style_bg_color(output,lv_color_hex(0x020906),0);
    lv_obj_set_style_text_color(output,lv_color_hex(0x36ff98),0);
    lv_obj_set_style_border_color(output,lv_color_hex(accent),0);
    lv_obj_set_style_border_width(output,1,0);
    lv_obj_set_style_text_font(output,&lv_font_unscii_16,0);
    lv_obj_set_style_opa(output,LV_OPA_TRANSP,LV_PART_CURSOR);
    lv_obj_clear_flag(output,LV_OBJ_FLAG_CLICK_FOCUSABLE);
    // Selecting a module is not a radio start: only the status command runs.
    send(v.mode);send(v.initial);nhPanelTick();
    return true;
}
void nhPanelDeactivate() {
    if(!root)return;
    opened=false;dirty=false;panelLog="";
    lv_obj_add_flag(root,LV_OBJ_FLAG_HIDDEN);
}
void nhPanelAppend(const String &line) {
    if(!opened||!output)return;
    panelLog+=line;
    if(panelLog.length()>6500)panelLog.remove(0,panelLog.length()-5500);
    dirty=true;
}
void nhPanelTick() {
    if(!root)return;
    updateComparison();
    nh_shell_network_badge(nhNexusBadge());
    if(opened&&linkLabel&&autoLabel){
        const char *link=nhNexusOwnsRadio()?"NX LINK":nhNexusEnrolled()?"START NX":"PAIR";
        const char *boot=nhNexusAutoWanted()?"DISABLE AUTO":"ENABLE AUTO";
        if(strcmp(lv_label_get_text(linkLabel),link))lv_label_set_text(linkLabel,link);
        if(strcmp(lv_label_get_text(autoLabel),boot))lv_label_set_text(autoLabel,boot);
    }
    if(!opened||!dirty||!output)return;
    const uint32_t now=millis();
    if(uint32_t(now-lastPaint)<75)return;
    lastPaint=now;dirty=false;
    lv_textarea_set_text(output,panelLog.c_str());
    lv_textarea_set_cursor_pos(output,LV_TEXTAREA_CURSOR_LAST);
}
