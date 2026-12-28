// SPDX-License-Identifier: MIT
// NH-NEXUS v1: a single independent NimBLE central, no TCP dependency.
// All radio state and GATT procedures are owned by the NimBLE event loop.
#include "NexusBle.h"
#include "NexusFrame.h"
#include "NexusComparison.h"
#include <Preferences.h>
#include <atomic>
#include <cJSON.h>
#include <esp_random.h>
#include <freertos/queue.h>
#include "nimble/nimble_port.h"
#include "nimble/nimble_npl.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_sm.h"
#include "os/os_mbuf.h"

namespace {
enum class Phase : uint8_t { Idle, Backoff, Scanning, Connecting, Security, Service,
    Characteristics, Descriptor, Subscribe, Ping, Ready, Request, Closing };
enum class Job : uint8_t { Start, Enroll, Stop, Confirm, Deny, Op };
struct Work {Job kind; NH1::Op op; uint32_t code; uint32_t prompt;};
struct Pin {uint8_t type; uint8_t addr[6];};
static_assert(sizeof(Pin)==7,"peer identity storage");
enum class EventKind:uint8_t { Text, SavePin, Response };
struct Event {EventKind kind; Pin pin; char msg[NH1::PAYLOAD+72];};
static QueueHandle_t jobs=nullptr, events=nullptr;
static Event hostEvent; // single NimBLE event-loop owner; avoid >1KB callback stack
static std::atomic<bool> owns{false}, ready{false}, synced{false};
static std::atomic<Phase> view{Phase::Idle};
static std::atomic<bool> havePin{false};
static bool autoStart=false,bootGuard=false; // foreground
static bool pinSaved=false; // foreground
static String lastC5; // foreground observation, not a liveness assertion
static Pin trusted{};
static const char *const ns="nh-nexus";
static Phase phase=Phase::Idle;
static bool following=false,enroll=false,confirmed=false,calloutReady=false;
static uint32_t due=0, enrolledUntil=0, compareCode=0;
static NH1::Comparison comparison;
static uint8_t ownType=0, failures=0;
static uint16_t conn=BLE_HS_CONN_HANDLE_NONE, svcStart=0, svcEnd=0, rx=0, tx=0, txEnd=0, cccd=0;
static ble_uuid_any_t service{},rxUuid{},txUuid{};
static ble_npl_callout timer;
static NH1::Frame frame;
static NH1::Op pending=NH1::Op::Ping;
static bool waiting=false, writing=false;
static char requestBytes[NH1::REQUEST+1];
static size_t writeLength=0,writeOffset=0,chunkSize=0;
static ble_addr_t peer{};
static int gap(struct ble_gap_event *,void *);
static int onSvc(uint16_t,const ble_gatt_error *,const ble_gatt_svc *,void *);
static int onChr(uint16_t,const ble_gatt_error *,const ble_gatt_chr *,void *);
static int onDsc(uint16_t,const ble_gatt_error *,uint16_t,const ble_gatt_dsc *,void *);
static int onSub(uint16_t,const ble_gatt_error *,ble_gatt_attr *,void *);
static int onWrite(uint16_t,const ble_gatt_error *,ble_gatt_attr *,void *);
static void sendChunk();
static void beginRequest(NH1::Op op,bool initial);

const char *phaseName(Phase p) {
    switch(p){
        case Phase::Idle:return "IDLE";case Phase::Backoff:return "RETRY WAIT";
        case Phase::Scanning:return "DISCOVERING";case Phase::Connecting:return "CONNECTING";
        case Phase::Security:return "AUTHENTICATING";case Phase::Service:return "SERVICE DISCOVERY";
        case Phase::Characteristics:return "CHARACTERISTICS";case Phase::Descriptor:return "DESCRIPTOR";
        case Phase::Subscribe:return "SUBSCRIBING";case Phase::Ping:return "VERIFYING PING";
        case Phase::Ready:return "READY";case Phase::Request:return "REQUEST";case Phase::Closing:return "CLOSING";
    }return "UNKNOWN";
}
void say(const char *msg) {
    if(!events)return;
    auto &e=hostEvent;e=Event{};e.kind=EventKind::Text;
    snprintf(e.msg,sizeof e.msg,"%s",msg);
    xQueueSend(events,&e,0);
}
void setPhase(Phase p,uint32_t timeout=0) {
    phase=p;view=p;due=millis()+timeout;
}
bool elapsed(uint32_t now,uint32_t target) {return int32_t(now-target)>=0;}
bool samePeer(const ble_addr_t &addr,const Pin &pin) {
    return addr.type==pin.type&&!memcmp(addr.val,pin.addr,6);
}
bool correctConnection(uint16_t h) {return conn!=BLE_HS_CONN_HANDLE_NONE&&h==conn;}
bool secure(uint16_t h) {
    ble_gap_conn_desc d{};
    return correctConnection(h)&&!ble_gap_conn_find(h,&d)&&
      d.sec_state.encrypted&&d.sec_state.authenticated&&d.sec_state.bonded&&
      d.sec_state.key_size>=16&&(enroll?confirmed:(havePin&&samePeer(d.peer_id_addr,trusted)));
}
void resetTransaction() {waiting=false;writing=false;writeOffset=writeLength=0;}
void scheduleRetry() {
    resetTransaction();ready=false;comparison.clear();confirmed=false;
    conn=BLE_HS_CONN_HANDLE_NONE;svcStart=svcEnd=rx=tx=txEnd=cccd=0;
    if(!following){owns=false;setPhase(Phase::Idle);return;}
    if(enroll&&elapsed(millis(),enrolledUntil)){
        following=enroll=false;owns=false;setPhase(Phase::Idle);say("Enrollment expired");return;
    }
    if(failures<5)++failures;
    setPhase(Phase::Backoff,1000u<<failures);
}
void closeLink(const char *why) {
    if(why)say(why);
    ready=false;resetTransaction();comparison.clear();
    if(phase==Phase::Scanning){
        setPhase(Phase::Closing,5000);
        const int rc=ble_gap_disc_cancel();
        if(!rc||rc==BLE_HS_EALREADY)scheduleRetry();
        return;
    }
    if(phase==Phase::Connecting){setPhase(Phase::Closing,5000);ble_gap_conn_cancel();return;}
    if(conn!=BLE_HS_CONN_HANDLE_NONE) {
        setPhase(Phase::Closing,5000);
        if(ble_gap_terminate(conn,BLE_ERR_REM_USER_CONN_TERM)==BLE_HS_ENOTCONN)scheduleRetry();
        return;
    }
    scheduleRetry();
}
void startScan() {
    if(ble_gap_disc_active()||ble_gap_conn_active()){
        setPhase(Phase::Backoff,2000);return;
    }
    ble_gap_disc_params p{};p.passive=0;p.filter_duplicates=1;
    setPhase(Phase::Scanning,12000);
    if(ble_gap_disc(ownType,10000,&p,gap,nullptr))scheduleRetry();
}
bool match(const ble_gap_disc_desc &d) {
    ble_hs_adv_fields fields{};
    if(ble_hs_adv_parse_fields(&fields,d.data,d.length_data))return false;
    for(unsigned i=0;i<fields.num_uuids128;++i)
        if(!ble_uuid_cmp(&fields.uuids128[i].u,&service.u))return true;
    return false;
}
void startSecurity() {
    ble_gap_conn_desc d{};
    if(ble_gap_conn_find(conn,&d)){closeLink("Connection descriptor unavailable");return;}
    if(!enroll&&(!havePin||!samePeer(d.peer_id_addr,trusted))){
        closeLink("Unenrolled NEXUS identity rejected");return;
    }
    setPhase(Phase::Security,45000);
    if(secure(conn)){
        setPhase(Phase::Service,10000);
        if(ble_gattc_disc_svc_by_uuid(conn,&service.u,onSvc,nullptr))closeLink("Service discovery rejected");
        return;
    }
    const int rc=ble_gap_security_initiate(conn);
    if(rc&&rc!=BLE_HS_EALREADY)closeLink("BLE security initiation failed");
}
int gap(ble_gap_event *e,void *) {
    switch(e->type){
    case BLE_GAP_EVENT_DISC:
        if(phase!=Phase::Scanning||!match(e->disc))break;
        peer=e->disc.addr;
        setPhase(Phase::Connecting,12000);
        if(ble_gap_disc_cancel()){
            scheduleRetry();break;
        }
        if(ble_gap_connect(ownType,&peer,10000,nullptr,gap,nullptr))scheduleRetry();
        break;
    case BLE_GAP_EVENT_DISC_COMPLETE:
        if(phase==Phase::Scanning||phase==Phase::Closing)scheduleRetry();
        break;
    case BLE_GAP_EVENT_CONNECT:
        if(e->connect.status){scheduleRetry();break;}
        conn=e->connect.conn_handle;
        if(!following||phase!=Phase::Connecting){closeLink("Stale connection closed");break;}
        startSecurity();break;
    case BLE_GAP_EVENT_PASSKEY_ACTION:
        if(!correctConnection(e->passkey.conn_handle))break;
        if(phase!=Phase::Security||!enroll||e->passkey.params.action!=BLE_SM_IOACT_NUMCMP){
            closeLink("Unexpected pairing request rejected");break;
        }
        compareCode=e->passkey.params.numcmp;
        comparison.show(compareCode);
        say("Compare the number on the P4 with the NEXUS pairing agent");
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        if(!correctConnection(e->enc_change.conn_handle))break;
        if(e->enc_change.status||!secure(conn)){closeLink("Authenticated bonded link required");break;}
        if(phase==Phase::Security){
            setPhase(Phase::Service,10000);
            if(ble_gattc_disc_svc_by_uuid(conn,&service.u,onSvc,nullptr))closeLink("Service discovery failed");
        }
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING:
        // Do not silently erase or replace an existing bond.
        return BLE_GAP_REPEAT_PAIRING_IGNORE;
    case BLE_GAP_EVENT_NOTIFY_RX: {
        auto &n=e->notify_rx;
        if(!correctConnection(n.conn_handle)||n.attr_handle!=tx)break;
        if(!n.indication||!waiting||!secure(conn)){closeLink("Unexpected or unauthenticated response");break;}
        uint8_t bytes[NH1::CHUNK];
        const unsigned len=OS_MBUF_PKTLEN(n.om);
        if(!len||len>sizeof bytes||os_mbuf_copydata(n.om,0,len,bytes)){
            closeLink("Invalid indication size");break;
        }
        const auto r=frame.push(bytes,len,millis());
        if(r==NH1::Result::Invalid||r==NH1::Result::Timeout)closeLink("Invalid response frame");
        break;
    }
    case BLE_GAP_EVENT_DISCONNECT:
        if(correctConnection(e->disconnect.conn.conn_handle))scheduleRetry();
        break;
    default:break;
    }
    return 0;
}
int onSvc(uint16_t h,const ble_gatt_error *err,const ble_gatt_svc *s,void *) {
    if(!correctConnection(h)||phase!=Phase::Service)return 0;
    if(!err->status&&s){if(svcStart){closeLink("Ambiguous NEXUS service");return 1;}
        svcStart=s->start_handle;svcEnd=s->end_handle;return 0;}
    if(err->status!=BLE_HS_EDONE||!svcStart||svcEnd<=svcStart){closeLink("NEXUS service missing");return 0;}
    setPhase(Phase::Characteristics,10000);
    if(ble_gattc_disc_all_chrs(h,svcStart,svcEnd,onChr,nullptr))closeLink("Characteristic discovery failed");
    return 0;
}
int onChr(uint16_t h,const ble_gatt_error *err,const ble_gatt_chr *c,void *) {
    if(!correctConnection(h)||phase!=Phase::Characteristics)return 0;
    if(!err->status&&c){
        if(tx&&c->def_handle>tx&&txEnd==svcEnd)txEnd=c->def_handle-1;
        if(!ble_uuid_cmp(&c->uuid.u,&rxUuid.u)){
            if(rx||!(c->properties&BLE_GATT_CHR_PROP_WRITE)){closeLink("Invalid RX characteristic");return 1;}
            rx=c->val_handle;
        } else if(!ble_uuid_cmp(&c->uuid.u,&txUuid.u)){
            if(tx||!(c->properties&BLE_GATT_CHR_PROP_INDICATE)){closeLink("Invalid TX characteristic");return 1;}
            tx=c->val_handle;txEnd=svcEnd;
        }
        return 0;
    }
    if(err->status!=BLE_HS_EDONE||!rx||!tx||txEnd<=tx){closeLink("NEXUS characteristic missing");return 0;}
    setPhase(Phase::Descriptor,10000);
    if(ble_gattc_disc_all_dscs(h,tx,txEnd,onDsc,nullptr))closeLink("Descriptor discovery failed");
    return 0;
}
int onDsc(uint16_t h,const ble_gatt_error *err,uint16_t chr,const ble_gatt_dsc *d,void *) {
    if(!correctConnection(h)||phase!=Phase::Descriptor)return 0;
    if(!err->status&&d){
        ble_uuid16_t expected=BLE_UUID16_INIT(0x2902);
        if(chr==tx&&!ble_uuid_cmp(&d->uuid.u,&expected.u)){
            if(cccd){closeLink("Ambiguous indication descriptor");return 1;}
            cccd=d->handle;
        }return 0;
    }
    if(err->status!=BLE_HS_EDONE||!cccd||!secure(h)){closeLink("Indication descriptor missing");return 0;}
    const uint8_t enabled[]={2,0};setPhase(Phase::Subscribe,10000);
    if(ble_gattc_write_flat(h,cccd,enabled,sizeof enabled,onSub,nullptr))closeLink("Subscribe failed");
    return 0;
}
int onSub(uint16_t h,const ble_gatt_error *err,ble_gatt_attr *,void *) {
    if(!correctConnection(h)||phase!=Phase::Subscribe)return 0;
    if(err->status||!secure(h)){closeLink("Subscription rejected");return 0;}
    beginRequest(NH1::Op::Ping,true);return 0;
}
void beginRequest(NH1::Op op,bool initial) {
    if(!secure(conn)){closeLink("Link security lost");return;}
    const uint32_t id=esp_random();pending=op;
    frame.reset(id,millis());
    writeLength=NH1::request(requestBytes,id,op);writeOffset=0;
    if(!writeLength){closeLink("Request encoding failed");return;}
    waiting=true;writing=false;setPhase(initial?Phase::Ping:Phase::Request,NH1::DEADLINE_MS);
    sendChunk();
}
void sendChunk() {
    if(!waiting||writing||writeOffset>=writeLength)return;
    chunkSize=std::min(NH1::CHUNK,writeLength-writeOffset);writing=true;
    if(ble_gattc_write_flat(conn,rx,requestBytes+writeOffset,chunkSize,onWrite,nullptr)){
        writing=false;closeLink("Request write failed");
    }
}
int onWrite(uint16_t h,const ble_gatt_error *err,ble_gatt_attr *,void *) {
    if(!correctConnection(h)||!waiting||!writing)return 0;
    writing=false;
    if(err->status){closeLink("Request write rejected");return 0;}
    writeOffset+=chunkSize;
    return 0; // next fragment is submitted by the host callout
}
void handleResult() {
    if(!waiting)return;
    const auto result=frame.tick(millis());
    if(result==NH1::Result::Waiting){sendChunk();return;}
    if(result==NH1::Result::Timeout||result==NH1::Result::Invalid){closeLink("NH1 response timeout or invalid frame");return;}
    if(writing||writeOffset!=writeLength){
        if(uint32_t(millis()-frame.began)>=NH1::DEADLINE_MS)closeLink("Final write acknowledgement timeout");
        return; // indication can precede the final write callback
    }
    if(!NH1::boundedJson(frame.body,frame.used)){closeLink("NH1 JSON structural bounds failed");return;}
    // Parse only bounded JSON. Never interpret a response as a command.
    const char *end=nullptr;
    cJSON *body=cJSON_ParseWithLengthOpts(frame.body,frame.used+1,&end,true);
    if(!body||!cJSON_IsObject(body)){cJSON_Delete(body);closeLink("Invalid NH1 JSON object");return;}
    if(phase==Phase::Ping){
        const bool pong=result==NH1::Result::Complete&&cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(body,"pong"));
        cJSON_Delete(body);
        if(!pong||!secure(conn)){closeLink("Authenticated PING failed");return;}
        if(enroll){
            ble_gap_conn_desc d{};
            if(ble_gap_conn_find(conn,&d)){closeLink("Peer identity unavailable");return;}
            auto &e=hostEvent;e=Event{};e.kind=EventKind::SavePin;e.pin.type=d.peer_id_addr.type;
            memcpy(e.pin.addr,d.peer_id_addr.val,6);
            if(xQueueSend(events,&e,0)!=pdTRUE){closeLink("Enrollment persistence queue full");return;}
            trusted=e.pin;havePin=true;enroll=false;
        }
        failures=0;ready=true;resetTransaction();setPhase(Phase::Ready);
        say("Authenticated NH1 PING verified; NEXUS READY");return;
    }
    if(result==NH1::Result::Error&&!cJSON_IsString(cJSON_GetObjectItemCaseSensitive(body,"code"))){
        cJSON_Delete(body);closeLink("Malformed NH1 error");return;
    }
    cJSON_Delete(body);
    auto &e=hostEvent;e=Event{};e.kind=EventKind::Response;
    const int prefix=snprintf(e.msg,sizeof e.msg,"%s %s: ",NH1::opName(pending),
                             result==NH1::Result::Complete?"OK":"ERR");
    if(prefix>0&&size_t(prefix)<sizeof e.msg){
        size_t j=prefix;
        for(size_t i=0;i<frame.used&&j+1<sizeof e.msg;++i){
            unsigned char c=frame.body[i];e.msg[j++]=(c>=32&&c<=126)?char(c):'.';
        }
        e.msg[j]=0;xQueueSend(events,&e,0);
    }
    resetTransaction();setPhase(Phase::Ready);
}
void pump(ble_npl_event *) {
    if(!synced)return;
    Work w{};
    for(unsigned i=0;i<4&&xQueueReceive(jobs,&w,0)==pdTRUE;++i){
        if(w.kind==Job::Stop){
            following=enroll=false;closeLink("NEXUS stopped");
        } else if(w.kind==Job::Start||w.kind==Job::Enroll){
            if(following||phase!=Phase::Idle){say("NEXUS already active");continue;}
            if(w.kind==Job::Enroll&&havePin){say("Existing enrolled peer preserved");owns=false;continue;}
            if(w.kind==Job::Start&&!havePin){say("Enroll NEXUS first");owns=false;continue;}
            following=true;enroll=w.kind==Job::Enroll;confirmed=false;
            enrolledUntil=millis()+120000;failures=0;owns=true;
            setPhase(Phase::Backoff,0);
        } else if(w.kind==Job::Confirm||w.kind==Job::Deny){
            if(!comparison.active(w.prompt)||!enroll||phase!=Phase::Security||elapsed(millis(),enrolledUntil)||elapsed(millis(),due)){say("No pairing comparison pending");continue;}
            if(w.kind==Job::Confirm&&w.code!=compareCode){say("Comparison mismatch; pairing rejected");}
            ble_sm_io io{};io.action=BLE_SM_IOACT_NUMCMP;
            io.numcmp_accept=(w.kind==Job::Confirm&&w.code==compareCode)?1:0;
            confirmed=io.numcmp_accept;comparison.clear();
            if(ble_sm_inject_io(conn,&io)||!confirmed){
                following=enroll=false;
                closeLink("Enrollment denied");
            }
        } else if(w.kind==Job::Op){
            if(phase==Phase::Ready)beginRequest(w.op,false);
            else say("NEXUS not ready or request pending");
        }
    }
    const uint32_t now=millis();
    if(enroll&&elapsed(now,enrolledUntil)){following=enroll=false;closeLink("Enrollment expired");}
    if(waiting)handleResult();
    if(phase==Phase::Backoff&&elapsed(now,due))startScan();
    else if(phase!=Phase::Idle&&phase!=Phase::Ready&&phase!=Phase::Backoff&&
            phase!=Phase::Ping&&phase!=Phase::Request&&elapsed(now,due)){
        if(phase==Phase::Closing){
            // Fail closed if controller never sends a termination event.
            following=false;ready=false;setPhase(Phase::Idle);
            say("Radio close timeout; reboot needed"); // owns remains true
        } else closeLink("NEXUS phase timeout");
    }
    ble_npl_callout_reset(&timer,ble_npl_time_ms_to_ticks32(50));
}
bool sendJob(Job k,NH1::Op op=NH1::Op::Ping,uint32_t code=0) {
    uint32_t digits=0;
    Work w{k,op,code,comparison.read(digits)};return jobs&&xQueueSend(jobs,&w,0)==pdTRUE;
}
}

void nhNexusLoad() {
    if(!jobs)jobs=xQueueCreate(8,sizeof(Work));
    if(!events)events=xQueueCreate(8,sizeof(Event));
    Preferences p;
    if(p.begin(ns,true)){
        Pin saved{};
        if(p.getBytesLength("peer")==sizeof saved&&p.getBytes("peer",&saved,sizeof saved)==sizeof saved&&saved.type<=3){
            trusted=saved;havePin=true;pinSaved=true;autoStart=p.getBool("auto",false);
            bootGuard=p.getBool("armed",false);
        }
        p.end();
    }
    if(bootGuard){
        autoStart=false;bootGuard=false;
        Preferences guard;
        if(guard.begin(ns,false)){guard.putBool("auto",false);guard.putBool("armed",false);guard.end();}
        say("Previous autonomous boot did not verify PING; auto-connect suspended");
    }
}
void nhNexusConfigureSecurity() {
    ble_hs_cfg.sm_io_cap=BLE_SM_IO_CAP_DISP_YES_NO;
    ble_hs_cfg.sm_bonding=1;ble_hs_cfg.sm_mitm=1;
    ble_hs_cfg.sm_sc=1;ble_hs_cfg.sm_sc_only=1;
    ble_hs_cfg.sm_our_key_dist=BLE_SM_PAIR_KEY_DIST_ENC|BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist=BLE_SM_PAIR_KEY_DIST_ENC|BLE_SM_PAIR_KEY_DIST_ID;
}
void nhNexusHostSync(uint8_t type) {
    if(!jobs||!events)return;
    if(ble_uuid_from_str(&service,NH1::SERVICE)||ble_uuid_from_str(&rxUuid,NH1::RX)||ble_uuid_from_str(&txUuid,NH1::TX)){
        say("NH1 UUID initialization failed");return;
    }
    ownType=type;synced=true;
    if(!calloutReady){
        if(ble_npl_callout_init(&timer,nimble_port_get_dflt_eventq(),pump,nullptr)){
            synced=false;say("NH1 host timer allocation failed");return;
        }
        calloutReady=true;
    }
    if(following)scheduleRetry();
    ble_npl_callout_reset(&timer,ble_npl_time_ms_to_ticks32(50));
}
void nhNexusHostReset() {
    synced=false;ready=false;comparison.clear();confirmed=false;resetTransaction();conn=BLE_HS_CONN_HANDLE_NONE;
    if(calloutReady)ble_npl_callout_stop(&timer);
    if(following)setPhase(Phase::Backoff,2000);
    else {owns=false;setPhase(Phase::Idle);}
}
uint32_t nhNexusPrompt(uint32_t &digits){return comparison.read(digits);}
bool nhNexusAnswer(uint32_t prompt,bool matches){
    uint32_t digits=0;
    if(!prompt||comparison.read(digits)!=prompt||!jobs||!synced)return false;
    Work answer{matches?Job::Confirm:Job::Deny,NH1::Op::Ping,digits,prompt};
    return xQueueSend(jobs,&answer,0)==pdTRUE;
}
bool nhNexusEnrolled(){return pinSaved;}
const char *nhNexusBadge(){
    if(ready)return "NX READY";
    if(owns)return "NX BUSY";
    return pinSaved?"NX IDLE":"OPEN";
}
bool nhNexusOwnsRadio(){return owns.load();}
bool nhNexusReady(){return ready.load();}
bool nhNexusAutoWanted(){return autoStart&&pinSaved;}
bool nhNexusArmBoot(){
    if(!nhNexusAutoWanted())return false;
    Preferences p;
    if(!p.begin(ns,false))return false;
    bool ok=p.putBool("armed",true)==sizeof(bool);p.end();
    bootGuard=ok;return ok;
}
String nhNexusLinkStatus() {
    return String("[NEXUS] ")+phaseName(view.load())+" | enrolled="+(havePin?"YES":"NO")+
        " | auto="+(autoStart?"ON":"OFF")+" | transport=BLE\n";
}
bool nhNexusCommand(const String &args,String &out) {
    String a=args;a.trim();a.toUpperCase();
    if(a==""||a=="HELP"){
        out="NH NEXUS ENROLL | START | STOP | LINK | PING | STATUS | NEXUS_STATUS | C5_STATUS | AUTO ON/OFF | CONFIRM <code> | DENY\n";return true;
    }
    if(a=="LINK"){out=nhNexusLinkStatus();return true;}
    if(a=="C5_RESULT"){out=lastC5.length()?String("[NEXUS] Last C5 observation: ")+lastC5+"\n":"[NEXUS] No C5 observation yet\n";return true;}
    if(a=="AUTO ON"||a=="AUTO OFF"){
        const bool enable=a=="AUTO ON";
        if(enable&&(!pinSaved||!ready)){out="[NEXUS] Verify authenticated enrollment before enabling boot auto-connect\n";return true;}
        Preferences p;
        if(!p.begin(ns,false)){out="[NEXUS] Settings unavailable\n";return true;}
        const bool ok=p.putBool("auto",enable)==sizeof(bool);p.end();
        if(ok){autoStart=enable;out=enable?"[NEXUS] Boot auto-connect enabled\n":"[NEXUS] Boot auto-connect disabled\n";}
        else out="[NEXUS] Settings write failed\n";
        return true;
    }
    if(!synced){out="[NEXUS] BLE host not ready\n";return true;}
    if(a=="START"||a=="ENROLL"){
        if(owns){out=nhNexusLinkStatus();return true;}
        if(a=="START"&&!havePin){out="[NEXUS] Enrollment required once\n";return true;}
        if(a=="ENROLL"&&havePin){out="[NEXUS] Existing enrolled peer preserved\n";return true;}
        if(ble_gap_disc_active()||ble_gap_conn_active()){out="[NEXUS] Stop manual BLE operation first\n";return true;}
        owns=true;
        if(!sendJob(a=="ENROLL"?Job::Enroll:Job::Start)){owns=false;out="[NEXUS] Request queue unavailable\n";}
        else out="[NEXUS] Discovery queued\n";
        return true;
    }
    if(a=="STOP"){out=sendJob(Job::Stop)?"[NEXUS] Stop queued\n":"[NEXUS] Queue unavailable\n";return true;}
    if(a=="DENY"){out=sendJob(Job::Deny)?"[NEXUS] Deny queued\n":"[NEXUS] Queue unavailable\n";return true;}
    if(a.startsWith("CONFIRM ")){
        String s=a.substring(8);bool ok=s.length()==6;
        for(unsigned i=0;i<s.length();++i)ok=ok&&s[i]>='0'&&s[i]<='9';
        out=ok&&sendJob(Job::Confirm,NH1::Op::Ping,uint32_t(s.toInt()))?"[NEXUS] Comparison confirmation queued\n":"[NEXUS] Invalid comparison or queue unavailable\n";
        return true;
    }
    NH1::Op op;
    if(a=="PING")op=NH1::Op::Ping;else if(a=="STATUS")op=NH1::Op::Status;
    else if(a=="NEXUS_STATUS")op=NH1::Op::NexusStatus;else if(a=="C5_STATUS")op=NH1::Op::C5Status;
    else {out="[NEXUS] Unsupported operation\n";return true;}
    if(!ready){out=nhNexusLinkStatus();return true;}
    out=sendJob(Job::Op,op)?"[NEXUS] Request queued\n":"[NEXUS] Queue unavailable\n";return true;
}
String nhNexusUpdate() {
    String output;
    if(!events)return output;
    if(bootGuard&&ready){
        Preferences p;
        if(p.begin(ns,false)){
            if(p.putBool("armed",false)==sizeof(bool))bootGuard=false;
            p.end();
        }
    }
    Event e{};
    for(unsigned i=0;i<4&&xQueueReceive(events,&e,0)==pdTRUE;++i){
        if(e.kind==EventKind::SavePin){
            Preferences p;bool ok=false;
            if(p.begin(ns,false)){ok=p.putBytes("peer",&e.pin,sizeof e.pin)==sizeof e.pin;p.end();}
            pinSaved=ok;
            if(!ok)sendJob(Job::Stop);
            output+=ok?"[NEXUS] Peer identity saved\n":"[NEXUS] Peer persistence failed; stopping\n";
        } else {
            if(e.kind==EventKind::Response&&!strncmp(e.msg,"C5_STATUS ",10))lastC5=e.msg;
            output+="[NEXUS] ";output+=e.msg;output+="\n";
        }
    }
    return output;
}
