// SPDX-License-Identifier: MIT
#include "NhPort.h"
#include "NhCore.h"
#include "NhSharedDict.h"
#include "NhDispatch.h"
#include "FourCastClient.h"
#include "../WifiStation.h"
#include <WiFi.h>
#include <esp_system.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <atomic>
#include <new>
#include <cstring>

namespace {
using namespace NHP4;
constexpr uint16_t c5Port=2323;
constexpr uint32_t deadlineMs=45000;
constexpr uint32_t freshMs=300000;
static Core core;
static NHWeather::Client weather;
static char weatherHost[16]{};
static bool started=false, scanObserved=false, targetSet=false, active=false, verified=false;
static uint32_t pingAt=0, faults=0, lastSample=0;
static uint8_t failures=0, target[4]{};
static std::atomic<bool> cancelRequested{false};
static QueueHandle_t results=nullptr;
enum class Outcome { Complete, Connect, Write, Timeout, Malformed, Closed, Cancelled };
struct Request { uint8_t ip[4]; char command[48]; uint32_t id; };
struct Result {
    Outcome outcome=Outcome::Closed;
    bool ping=false, truncated=false;
    char command[48]{};
    char text[NH::C5Frame::OUT+1]{};
};
static Result lastResult{}, workerResult{};
static NH::C5Frame frame;
static bool haveResult=false;
static char text[6144];

const char *outcomeName(Outcome v) {
    switch(v) {
        case Outcome::Complete: return "COMPLETE";
        case Outcome::Connect: return "CONNECT FAILED";
        case Outcome::Write: return "WRITE FAILED";
        case Outcome::Timeout: return "TIMEOUT";
        case Outcome::Malformed: return "MALFORMED FRAME";
        case Outcome::Closed: return "CLOSED BEFORE END";
        case Outcome::Cancelled: return "CANCELLED";
    }
    return "UNKNOWN";
}

bool fresh() { return verified && uint32_t(millis()-pingAt)<=freshMs; }
Metrics metrics(bool detailed=false, bool imageSize=false) {
    Metrics m;
    m.monotonicUs=uint64_t(esp_timer_get_time());
    m.heap=ESP.getFreeHeap();
    if(detailed) {
        m.heapMin=ESP.getMinFreeHeap();
        m.heapLargest=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
        m.psram=ESP.getFreePsram(); m.flash=ESP.getFlashChipSize();
        m.cpuMhz=ESP.getCpuFreqMHz(); m.reset=uint32_t(esp_reset_reason());
        if(imageSize) {
            static const uint32_t cachedAppSize=ESP.getSketchSize();
            m.app=cachedAppSize;
        }
    }
    m.faults=faults;
    m.wifi=WiFi.status()==WL_CONNECTED;
    m.bleActive=scanObserved; m.c5Fresh=m.wifi&&fresh(); m.c5Failures=failures;
    return m;
}

void runRequest(const Request &r) {
    workerResult=Result{};
    strcpy(workerResult.command,r.command);
    workerResult.ping=!strcmp(r.command,"PING");
    char id[9], request[80];
    snprintf(id,sizeof id,"%08lx",(unsigned long)r.id);
    frame.reset(id,workerResult.ping);
    const int n=snprintf(request,sizeof request,"@C5 %s %s\n",id,r.command);
    if (cancelRequested.load()) { workerResult.outcome=Outcome::Cancelled; return; }
    WiFiClient client;
    if (!client.connect(IPAddress(r.ip[0],r.ip[1],r.ip[2],r.ip[3]),c5Port,2000)) {
        workerResult.outcome=Outcome::Connect; return;
    }
    if (cancelRequested.load()) { client.stop(); workerResult.outcome=Outcome::Cancelled; return; }
    if (n<=0 || size_t(n)>=sizeof request ||
        client.write(reinterpret_cast<const uint8_t *>(request),size_t(n))!=size_t(n)) {
        client.stop(); workerResult.outcome=Outcome::Write; return;
    }
    const uint32_t start=millis();
    while (uint32_t(millis()-start)<deadlineMs) {
        if (cancelRequested.load()) { workerResult.outcome=Outcome::Cancelled; break; }
        for(unsigned budget=0;budget<512 && client.available();++budget) {
            const int v=client.read();
            if(v<0) break;
            frame.push(static_cast<unsigned char>(v));
            if(frame.done||frame.error) break;
        }
        if(frame.error) { workerResult.outcome=Outcome::Malformed; break; }
        if(frame.done) {
            workerResult.outcome=Outcome::Complete;
            workerResult.truncated=frame.truncated;
            memcpy(workerResult.text,frame.text,frame.used+1);
            break;
        }
        if(!client.connected()&&!client.available()) {workerResult.outcome=Outcome::Closed;break;}
        workerResult.outcome=Outcome::Timeout;
        delay(10);
    }
    client.stop();
    if(cancelRequested.load()) {
        workerResult.outcome=Outcome::Cancelled; workerResult.text[0]=0;
    }
}
void worker(void *arg) {
    Request *request=static_cast<Request *>(arg);
    runRequest(*request);
    delete request;
    xQueueOverwrite(results,&workerResult);
    vTaskDelete(nullptr);
}
void consume() {
    if(!active||!results||xQueueReceive(results,&lastResult,0)!=pdTRUE) return;
    active=false; haveResult=true;
    if(lastResult.outcome==Outcome::Complete && lastResult.ping) {
        verified=true; pingAt=millis();
    } else if(lastResult.outcome!=Outcome::Complete && lastResult.outcome!=Outcome::Cancelled) {
        verified=false;
        if(failures<UINT8_MAX) ++failures;
        if(faults<UINT32_MAX) ++faults;
    }
}
void queue(const char *command, Reply &out) {
    if(!c5Allowed(command)) {out.add("ERR C5 command not in read-only allowlist\n");return;}
    if(active){out.add("ERR C5 BUSY; use NH C5 RESULT or CANCEL\n");return;}
    if(weather.phase){out.add("ERR 4CAST request active; wait or cancel\n");return;}
    if(!targetSet){out.add("ERR set NH C5 TARGET <private IPv4> first\n");return;}
    if(WiFi.status()!=WL_CONNECTED){out.add("ERR connect Wi-Fi using existing Mode 14\n");return;}
    if(scanObserved){out.add("ERR stop BLE scan before C5 request\n");return;}
    if(!results) results=xQueueCreate(1,sizeof(Result));
    if(!results) {out.add("ERR C5 result queue allocation\n");return;}
    auto *r=new(std::nothrow) Request{};
    if(!r){out.add("ERR C5 request allocation\n");return;}
    memcpy(r->ip,target,4); strcpy(r->command,command); r->id=esp_random();
    cancelRequested=false; active=true;
    if(xTaskCreate(worker,"nh-c5",8192,r,2,nullptr)!=pdPASS) {
        active=false; delete r; out.add("ERR C5 worker allocation\n");return;
    }
    haveResult=false;
    out.add("QUEUED C5 %s; use NH C5 RESULT\n",command);
}

bool forecast(const char *cmd, Reply &out) {
    if(!strcmp(cmd,"NH 4CAST")) {
        out.add("NH 4CAST HOST <private IPv4> | <ZIP> [C/F] | STATUS | CANCEL\n");
        return true;
    }
    if(strncmp(cmd,"NH 4CAST ",9)) return false;
    const char *arg=cmd+9;
    if(!strncmp(arg,"HOST ",5)) {
        uint8_t ip[4];
        if(weather.phase){out.add("ERR forecast request active\n");return true;}
        if(!privateTarget(arg+5,ip)){out.add("ERR private IPv4 required\n");return true;}
        snprintf(weatherHost,sizeof weatherHost,"%u.%u.%u.%u",unsigned(ip[0]),unsigned(ip[1]),unsigned(ip[2]),unsigned(ip[3]));
        weather.view=NHWeather::View{}; weather.lastFailed=false; weather.status="SET ZIP";
        out.add("4CAST NEXUS host set for this boot only.\n");
        return true;
    }
    if(!strcmp(arg,"CANCEL")) {if(weather.phase)weather.cancel();out.add("4CAST request stopped\n");return true;}
    if(!strcmp(arg,"STATUS")||!strcmp(arg,"SHOW")) {
        const auto &v=weather.view;
        out.add("4CAST %s | %s\n",weatherHost[0]?"HOST SET":"HOST UNSET",weather.status);
        if(!v.valid){out.add("NO VERIFIED FORECAST RECORD\n");return true;}
        if(weather.lastFailed)out.add("LAST REQUEST FAILED; showing last record\n");
        else if(weather.phase)out.add("REQUEST ACTIVE; showing last record\n");
        out.add("%s | %d %c | %s | %s | AGE=%lu s %s\n",
                v.place,int(v.temp),v.units,v.sky,v.wind,(unsigned long)v.ageSeconds(millis()),
                v.old(millis())?"STALE":"FRESH BY RECORD AGE");
        for(unsigned i=0;i<v.nd;++i) {
            const auto &d=v.d[i];
            out.add("%s HI=%d ",d.name,int(d.hi));
            if(d.lo==INT16_MIN)out.add("LO=N/A ");else out.add("LO=%d ",int(d.lo));
            if(d.pop<0)out.add("RAIN=N/A ");else out.add("RAIN=%d%% ",int(d.pop));
            out.add("%s\n",d.sky);
        }
        if(!v.hasAlerts)out.add("ALERTS=UNKNOWN\n");
        else {
            out.add("ALERTS=%d %s | AGE_AT_RECEIPT=%ld s\n",int(v.alertCount),v.alertsStale?"STALE":"REPORTED",(long)v.alertAge);
            for(unsigned i=0;i<v.nw;++i)out.add("%s until %s\n",v.w[i].event,v.w[i].until);
        }
        return true;
    }
    const size_t n=strlen(arg);
    char zip[6]{};
    if(n==5||n==7)memcpy(zip,arg,5);
    const char unit=n==7?arg[6]:'F';
    if(!NHWeather::zipValid(zip)||(n==7&&arg[5]!=' ')||(unit!='F'&&unit!='C')) {
        out.add("Usage: NH 4CAST <5-digit ZIP> [C/F]\n");return true;
    }
    if(active||weather.phase||scanObserved){out.add("ERR stop active C5 / forecast / BLE session first\n");return true;}
    if(!weatherHost[0]||WiFi.status()!=WL_CONNECTED){out.add("ERR set 4CAST HOST and connect Wi-Fi\n");return true;}
    if(weather.start(weatherHost,zip,unit,millis()))out.add("4CAST requested; use NH 4CAST STATUS\n");
    else out.add("4CAST %s\n",weather.status);
    return true;
}

bool bridge(const char *cmd, Reply &out) {
    if(!strncmp(cmd,"NH C5 ",6)) {
        const char *sub=cmd+6;
        if(!strncmp(sub,"TARGET ",7)) {
            uint8_t ip[4];
            if(active){out.add("ERR C5 BUSY\n");return true;}
            if(!privateTarget(sub+7,ip)) {out.add("ERR private IPv4 required\n");return true;}
            memcpy(target,ip,4);targetSet=true;verified=false;haveResult=false;failures=0;
            out.add("C5 target set for this boot only.\n");
        } else if(!strcmp(sub,"LINK")) {
            out.add("C5_TARGET=%s REQUEST=%s PING=%s FAILURES=%u\n"
                    "Framed observation only; legacy transport is not authenticated.\n",
                targetSet?"SET":"UNSET",active?"BUSY":"IDLE",fresh()?"FRESH":"UNVERIFIED",unsigned(failures));
        } else if(!strcmp(sub,"CANCEL")) {
            if(active){cancelRequested=true;out.add("C5 cancellation requested\n");}
            else out.add("C5 no request active\n");
        } else if(!strcmp(sub,"RESULT")) {
            consume();
            if(active)out.add("C5 request pending\n");
            else if(!haveResult)out.add("C5 no result\n");
            else {
                out.add("C5 %s | %s%s\n",lastResult.command,outcomeName(lastResult.outcome),
                        lastResult.truncated?" | PARTIAL / OUTPUT CAP":"");
                if(lastResult.outcome==Outcome::Complete)out.add("%s",lastResult.text);
            }
        } else queue(sub,out);
        return true;
    }
    if(!strncmp(cmd,"NH MESH ",8)){queue(cmd+3,out);return true;}
    return false;
}
}

void nhPortSetModeHook(NHP4::ModeHook hook) { core.modeHook=hook; }
void nhPortBegin() {
    if(started)return;
    core.begin(esp_random()); started=true;
    core.tick(metrics());
}
void nhPortTick(bool bleActive) {
    if(!started)return;
    scanObserved=bleActive;
    const bool wifi=WiFi.status()==WL_CONNECTED;
    if(!wifi)verified=false;
    if(active&&(!wifi||bleActive))cancelRequested=true;
    if(weather.phase) {
        if(!wifi||bleActive)weather.cancel("LINK / BLE CANCEL");
        else weather.tick(millis());
    }
    consume();
    const uint32_t now=millis();
    if(uint32_t(now-lastSample)>=250) {lastSample=now;core.tick(metrics());}
}
bool nhPortCommand(const String &verb, const String &args, String &output) {
    char expanded[256];
    switch (NHShared::preparePortCommand(verb.c_str(), args.c_str(), expanded, sizeof expanded)) {
    case NHShared::PortPrep::Ignore: return false;
    case NHShared::PortPrep::TooLong:
        output = "ERR command too long\n";
        return true;
    case NHShared::PortPrep::BadExpand:
        output = "ERR alias expansion failed\n";
        return true;
    case NHShared::PortPrep::Ok: break;
    }
    String cmd = expanded;
    Reply reply(text,sizeof text);
    const NHP4::Owner owner=NHP4::dispatch(core,cmd.c_str(),reply,
        [&]{output=wifiStationStatus();
            output+=fresh()?"C5 framed ping fresh\n":"C5 framed ping unverified\n";},
        [&](const char *c){return metrics(true,!strcmp(c,"NH SYSTEM")||!strcmp(c,"NH STATUS"));},
        [&](const char *c,Reply &r){return forecast(c,r);},
        [&](const char *c,Reply &r){return bridge(c,r);});
    if(owner==NHP4::Owner::Netinfo)return true;
    output=reply.data;
    return true;
}
