// Station connection loop adapted from geo-tp/ESP32-Bit-Pirate v1.9,
// src/Services/WifiService.cpp. See LICENSE-ESP32-Bit-Pirate.
#include "WifiStation.h"
#include "NetworkList.h"
#include "WifiProfilePick.h"

#include <WiFi.h>
#include <esp_wifi.h>
#include <esp32-hal-hosted.h>
#include <Preferences.h>
#include <atomic>
#include <string>

#if __has_include("WexpWifiProfile.h")
#include "WexpWifiProfile.h"
#else
static constexpr char wifiSsid[] = "";
static constexpr char wifiPassword[] = "";
#endif

namespace {
struct Profile {
    char ssid[33];
    char password[64];
};
// Optional fallback profiles are supplied only by a private local header.
#ifdef WEXP_PRIVATE_BOOT_FALLBACKS
static constexpr Profile bootAlternates[] = WEXP_PRIVATE_BOOT_FALLBACKS;
#else
static constexpr Profile bootAlternates[] = {{"",""}};
#endif
constexpr unsigned alternateCount=sizeof bootAlternates/sizeof bootAlternates[0];
static_assert(alternateCount<=2,"bounded boot fallback budget");
enum class Source { BuiltIn, Saved, Temporary };
Profile active{};
Source source = Source::BuiltIn;
constexpr const char *storeName = "wexp-wifi";
constexpr const char *storeKey = "profile";

bool valid(const Profile &p)
{
    size_t n = strnlen(p.ssid, sizeof(p.ssid));
    size_t k = strnlen(p.password, sizeof(p.password));
    return n >= 1 && n <= 32 && k >= 8 && k <= 63;
}

void fallback()
{
    active = {};
    source = Source::BuiltIn;
    if (strlen(wifiSsid) <= 32 && strlen(wifiPassword) <= 63) {
        strcpy(active.ssid, wifiSsid);
        strcpy(active.password, wifiPassword);
    }
}

enum class State { Idle, Connecting, Connected, Failed, Disconnecting, DisconnectFailed };
std::atomic<State> state{State::Idle};
std::atomic<int> lastResult{WL_IDLE_STATUS};
State reportedState = State::Idle;
std::atomic<bool> stopPending{false};
// The console owns boot scheduling; the worker owns the hosted STA lifecycle.
bool bootPending=true, bootCycle=false, startingAuto=false;
// Console-owned retry gate. Explicit stop/scan/profile change or NEXUS ownership cancels it.
bool reconnectAllowed=true, reconnectWaiting=false;
uint32_t reconnectSince=0;
constexpr uint32_t reconnectDelayMs=30000;
unsigned bootAlternateIndex=0;
std::atomic<bool> automaticAttempt{false}, staResident{false}, staInitAttempted{false};
std::atomic<int> staInitRc{-1}, lastDisconnectRc{-1}, lastModeRc{-1}, lastClearRc{-1};
bool connectOutstanding=false; // serialized radio worker only


std::atomic<bool> recording{false}, associated{false}, gotIP{false};
std::atomic<int> reason{-1};
std::atomic<bool> beginFailed{false}, timedOut{false};
std::atomic<int> diagScanHits{0};
std::atomic<int> diagBestRssi{-127};
std::atomic<int> diagChannel{0};
std::atomic<int> diagAuth{-1};
std::atomic<int> diagSeenAuthMask{0};
std::atomic<bool> diagDirected{false};
std::atomic<bool> diagProtocolLimited{false};
std::atomic<bool> diagBssidFound{false};
std::atomic<int> diagScanRc{-1}, diagProtoBefore{-1}, diagProtoSetRc{-1},
                 diagProtoReadRc{-1}, diagProtoAfter{-1};
std::atomic<uint32_t> hostVersion{0}, slaveVersion{0};
struct AttemptEvidence {
    std::atomic<bool> used{false}, directed{false}, assoc{false}, ip{false};
    std::atomic<int> firstReason{-1}, lastReason{-1}, stationStatus{-1},
                     configRc{-1}, connectRc{-1}, readbackRc{-1},
                     ssidMatch{-1}, pskMatch{-1};
    void reset(bool direction) {
        directed=direction; assoc=false; ip=false; firstReason=-1; lastReason=-1;
        stationStatus=-1; configRc=-1; connectRc=-1; readbackRc=-1;
        ssidMatch=-1; pskMatch=-1; used=true;
    }
};
AttemptEvidence attempts[2];
std::atomic<int> activeAttempt{-1};
bool observing = false;
bool attempted = false;
String lastScan = "[Wi-Fi] Scan not run\n";

void stationEvent(arduino_event_id_t id, arduino_event_info_t info)
{
    if (!recording.load()) return;
    const int slot=activeAttempt.load();
    if (slot<0 || slot>1) return;
    auto &a=attempts[slot];
    if (id == ARDUINO_EVENT_WIFI_STA_CONNECTED) {associated=true; a.assoc=true;}
    if (id == ARDUINO_EVENT_WIFI_STA_GOT_IP) {gotIP=true; a.ip=true;}
    if (id == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
        const int r=info.wifi_sta_disconnected.reason;
        reason=r; a.lastReason=r;
        int unset=-1;
        a.firstReason.compare_exchange_strong(unset,r);
    }
}

static const char *reasonGuide(int code)
{
    switch (code) {
    case 1:   return "UNSPECIFIED (internal/remote)";
    case 2:   return "AUTH_EXPIRE";
    case 15:  return "4WAY_HANDSHAKE_TIMEOUT (often wrong PSK)";
    case 200: return "BEACON_TIMEOUT";
    case 201: return "NO_AP_FOUND (connect-time AP selection; cause not determined)";
    case 202: return "AUTH_FAIL";
    case 203: return "ASSOC_FAIL";
    case 204: return "HANDSHAKE_TIMEOUT";
    case 205: return "CONNECTION_FAIL (generic connection failure)";
    default:  return nullptr;
    }
}

static String authMaskText(int mask)
{
    String s;
    if (mask & 1) s += "OPEN ";
    if (mask & 2) s += "WEP ";
    if (mask & 4) s += "WPA ";
    if (mask & 8) s += "WPA2 ";
    if (mask & 16) s += "WPA3 ";
    if (mask & 32) s += "OTHER ";
    if (!s.length()) s = "none ";
    return s;
}

String evidence()
{
    if (!attempted) return "[Wi-Fi] No connection attempt this boot\n";
    String out;
    if (!observing) out += "[Wi-Fi] Event listener unavailable\n";
    out += "[Wi-Fi] Events since connect: ";
    out += associated ? "associated" : "association unobserved";
    out += gotIP ? ", IP acquired\n" : ", IP unobserved\n";
    auto version=[](uint32_t v) -> String {
        if(!v) return String("UNKNOWN");
        return String(v>>16)+"."+String((v>>8)&255)+"."+String(v&255);
    };
    out += "[Wi-Fi] Hosted host="+version(hostVersion.load())+" C6="+version(slaveVersion.load())+"\n";
    out += "[Wi-Fi] STA resident="+String(staResident.load()?1:0)+" init_ok="+String(staInitRc.load())+
           " mode_rc="+String(lastModeRc.load())+" disconnect_rc="+String(lastDisconnectRc.load())+" clear_rc="+String(lastClearRc.load())+"\n";
    out += "[Wi-Fi] Strategy="+String(automaticAttempt.load()?"boot auto":"manual")+"\n";
    if(automaticAttempt) {
        out += "[Wi-Fi] Boot/recovery direct join; pre-association scan skipped";
    } else {
        out += "[Wi-Fi] Pre-assoc scan rc=" + String(diagScanRc.load())+" hits="+String(diagScanHits.load());
        out += " bestRssi=" + String(diagBestRssi.load()) + " dBm";
        out += " ch=" + String(diagChannel.load());
        out += diagBssidFound.load() ? " BSSID=yes" : " BSSID=no";
        out += diagDirected.load() ? " directed=yes" : " directed=no";
    }
    out += diagProtocolLimited.load() ? " proto=BGN confirmed\n" : " proto=unconfirmed\n";
    out += "[Wi-Fi] Protocol before="+String(diagProtoBefore.load())+" set_rc="+String(diagProtoSetRc.load())+
           " read_rc="+String(diagProtoReadRc.load())+" after="+String(diagProtoAfter.load())+"\n";
    for(unsigned i=0;i<2;++i) {
        const auto &a=attempts[i];
        if(!a.used.load())continue;
        out += "[Wi-Fi] Attempt "+String(i+1)+(a.directed.load()?" directed":" undirected")+
               " config_ok="+String(a.configRc.load())+" connect_rc="+String(a.connectRc.load())+
               " readback_rc="+String(a.readbackRc.load())+" ssid_match="+String(a.ssidMatch.load())+
               " psk_match="+String(a.pskMatch.load())+" assoc="+String(a.assoc.load()?1:0)+
               " ip="+String(a.ip.load()?1:0)+" first_reason="+String(a.firstReason.load())+
               " last_reason="+String(a.lastReason.load())+" status="+String(a.stationStatus.load())+"\n";
    }
    out += "[Wi-Fi] Seen auth for profile SSID: " + authMaskText(diagSeenAuthMask.load()) + "\n";
    const int auth = diagAuth.load();
    if (auth >= 0) out += "[Wi-Fi] Chosen BSS auth mode " + String(auth) + "\n";
    const int code = reason.load();
    if (code < 0) return out + "[Wi-Fi] No disconnect reason captured\n";
    const char *name = WiFi.disconnectReasonName(static_cast<wifi_err_reason_t>(code));
    const char *guide = reasonGuide(code);
    out += "[Wi-Fi] Last disconnect reason " + String(code) + " ";
    out += name ? name : "UNKNOWN";
    if (guide) {
        out += "\n[Wi-Fi] Reason guide: ";
        out += guide;
    }
    out += "\n";
    return out;
}

// Once per P4 boot. Arduino WiFi.mode(NULL)/enableSTA(false) tears down
// ESP-Hosted; core 3.3.6 cannot reliably reconfigure the SDIO transport
// in this board after that teardown. Keep STA resident while unassociated.
bool ensureStation() {
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    if(!staInitAttempted.exchange(true)) {
        const bool ok=WiFi.STA.begin(false);
        staInitRc=ok?1:0;
        staResident=ok;
    }
    if(!staResident)return false;
    wifi_mode_t mode=WIFI_MODE_NULL;
    const esp_err_t rc=esp_wifi_get_mode(&mode);
    lastModeRc=rc;
    if(rc!=ESP_OK || !(mode & WIFI_MODE_STA)) {
        // Do not trigger Arduino's implicit second hosted initialization.
        staResident=false;
        return false;
    }
    return true;
}

bool stopAssociation() {
    recording=false; activeAttempt=-1;
    if(!staResident) return !connectOutstanding;
    if(!connectOutstanding && WiFi.status()!=WL_CONNECTED) return true;
    WiFi.setAutoReconnect(false);
    // Never erase the application's private profile or tear down SDIO.
    const esp_err_t rc=esp_wifi_disconnect();
    lastDisconnectRc=rc;
    delay(400);
    if(rc!=ESP_OK && rc!=ESP_ERR_WIFI_NOT_CONNECT)return false;
    // Arduino may perform its one internal first-connect retry after a
    // voluntary reason it does not recognize. On explicit disconnect or
    // timeout, clear only the volatile remote STA config after disconnect;
    // this prevents a stale reconnect from using the previous PSK.
    wifi_config_t empty{};
    const esp_err_t cleared=esp_wifi_set_config(WIFI_IF_STA,&empty);
    lastClearRc=cleared;
    if(cleared!=ESP_OK) return false;
    if(WiFi.status()==WL_CONNECTED) {
        const esp_err_t again=esp_wifi_disconnect();
        lastDisconnectRc=again;
        if(again!=ESP_OK && again!=ESP_ERR_WIFI_NOT_CONNECT)return false;
        delay(400);
    }
    connectOutstanding=false;
    return WiFi.status()!=WL_CONNECTED;
}

bool connectStation(const std::string &ssid, const std::string &password, unsigned long timeoutMs)
{
    recording=false; activeAttempt=-1;
    for(auto &a:attempts) a.used=false;
    diagScanRc=-1;diagProtoBefore=-1;diagProtoSetRc=-1;diagProtoReadRc=-1;diagProtoAfter=-1;
    hostVersion=0;slaveVersion=0;
    diagScanHits = 0;
    diagBestRssi = -127;
    diagChannel = 0;
    diagAuth = -1;
    diagSeenAuthMask = 0;
    diagDirected = false;
    diagProtocolLimited = false;
    diagBssidFound = false;
    beginFailed = false;
    timedOut = false;
    associated = false;
    gotIP = false;
    reason = -1;

    if (!ensureStation()) {
        beginFailed=true; lastResult=WL_CONNECT_FAILED; return false;
    }
    // Do not disconnect a freshly initialized idle STA. In core 3.3.6
    // STA_LEAVING can provoke the first-connect retry on stale config.
    if(connectOutstanding && !stopAssociation()) {
        beginFailed=true; lastResult=WL_CONNECT_FAILED; return false;
    }
    // Read cached versions from the initialized Arduino hosted transport.
    uint32_t major=0,minor=0,patch=0;
    hostedGetHostVersion(&major,&minor,&patch);
    hostVersion=(major<<16)|(minor<<8)|patch;
    major=minor=patch=0;
    hostedGetSlaveVersion(&major,&minor,&patch);
    slaveVersion=(major<<16)|(minor<<8)|patch;
    if (stopPending) return false;

    WiFi.setSleep(false);
#if defined(WIFI_PROTOCOL_11B) && defined(WIFI_PROTOCOL_11G) && defined(WIFI_PROTOCOL_11N)
    constexpr uint8_t bgn=WIFI_PROTOCOL_11B|WIFI_PROTOCOL_11G|WIFI_PROTOCOL_11N;
    uint8_t protocol=0;
    if(esp_wifi_get_protocol(WIFI_IF_STA,&protocol)==ESP_OK) diagProtoBefore=protocol;
    const esp_err_t setRc=esp_wifi_set_protocol(WIFI_IF_STA,bgn);
    diagProtoSetRc=setRc;
    protocol=0;
    const esp_err_t readRc=esp_wifi_get_protocol(WIFI_IF_STA,&protocol);
    diagProtoReadRc=readRc;
    if(readRc==ESP_OK) diagProtoAfter=protocol;
    diagProtocolLimited=(setRc==ESP_OK && readRc==ESP_OK && protocol==bgn);
#endif
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    WiFi.setMinSecurity(WIFI_AUTH_WPA2_PSK);

    uint8_t ap[6] = {};
    int32_t channel = 0;
    int32_t best = -1000;
    int chosenAuth = -1;
    int hits = 0;
    int strongestMatch=-127;
    int mask = 0;

    // Passive scan failure must not prevent the driver's own association scan.
    // Manual c retains the original directed/undirected diagnostic strategy.
    const int count = automaticAttempt ? -1 : WiFi.scanNetworks(false, false, true, 300);
    diagScanRc=count;
    for (int i = 0; i < count && i < 256; ++i) {
        if (WiFi.SSID(i) != ssid.c_str()) continue;
        hits++;
        const int32_t rssi=WiFi.RSSI(i);
        if(rssi>strongestMatch) strongestMatch=rssi;
        const auto auth = WiFi.encryptionType(i);
        if (auth == WIFI_AUTH_OPEN) mask |= 1;
        else if (auth == WIFI_AUTH_WEP) mask |= 2;
        else if (auth == WIFI_AUTH_WPA_PSK) mask |= 4;
        else if (auth == WIFI_AUTH_WPA2_PSK) mask |= 8;
        else if (auth == WIFI_AUTH_WPA_WPA2_PSK) mask |= 4|8;
        else if (auth == WIFI_AUTH_WPA3_PSK) mask |= 16;
        else if (auth == WIFI_AUTH_WPA2_WPA3_PSK) mask |= 8|16;
        else mask |= 32;

        if (auth != WIFI_AUTH_WPA2_PSK && auth != WIFI_AUTH_WPA_WPA2_PSK &&
            auth != WIFI_AUTH_WPA3_PSK && auth != WIFI_AUTH_WPA2_WPA3_PSK) continue;
        const uint8_t *mac = WiFi.BSSID(i);
        if (mac && rssi > best) {
            best = rssi;
            channel = WiFi.channel(i);
            chosenAuth = int(auth);
            memcpy(ap, mac, sizeof(ap));
        }
    }
    if(!automaticAttempt) WiFi.scanDelete();
    diagScanHits = hits;
    diagSeenAuthMask = mask;
    diagBestRssi=strongestMatch;
    if (channel > 0) {
        diagChannel = channel;
        diagAuth = chosenAuth;
        diagBssidFound = true;
    }
    delay(200);
    if (stopPending) return false;
    // Automatic boot/recovery executes one undirected join; the driver handles AP selection.

    unsigned nextSlot=0;
    auto attempt = [&](bool directed) -> bool {
        auto &a=attempts[nextSlot];
        a.reset(directed);
        activeAttempt=nextSlot++;
        associated=false; gotIP=false; reason=-1; diagDirected=directed;
        // A configuration-only call separates the Arduino config/DHCP setup
        // from the actual remote esp_wifi_connect RPC. No extra connect.
        const bool configured=WiFi.STA.connect(ssid.c_str(),password.c_str(),
                                    directed?channel:0,directed?ap:nullptr,false);
        a.configRc=configured?1:0;
        if(!configured) {
            beginFailed=true; lastResult=WL_CONNECT_FAILED;return false;
        }
        // Compare the remote config in RAM, without exposing either string.
        // A mismatch may reflect redaction, not necessarily config corruption.
        wifi_config_t readback{};
        const esp_err_t configRead=esp_wifi_get_config(WIFI_IF_STA,&readback);
        a.readbackRc=configRead;
        if(configRead==ESP_OK) {
            a.ssidMatch=(strnlen(reinterpret_cast<const char*>(readback.sta.ssid),sizeof readback.sta.ssid)==ssid.size() &&
                         !memcmp(readback.sta.ssid,ssid.data(),ssid.size()))?1:0;
            a.pskMatch=(strnlen(reinterpret_cast<const char*>(readback.sta.password),sizeof readback.sta.password)==password.size() &&
                         !memcmp(readback.sta.password,password.data(),password.size()))?1:0;
        }
        volatile uint8_t *wipe=reinterpret_cast<volatile uint8_t*>(&readback);
        for(size_t i=0;i<sizeof readback;++i)wipe[i]=0;
        if(stopPending)return false;
        recording=true;
        const esp_err_t rc=esp_wifi_connect();
        a.connectRc=rc;
        if(rc!=ESP_OK) {
            recording=false; beginFailed=true; lastResult=WL_CONNECT_FAILED;
            return false;
        }
        connectOutstanding=true;
        const unsigned long start=millis();
        while(!stopPending && WiFi.status()!=WL_CONNECTED && millis()-start<timeoutMs) delay(100);
        const auto status=WiFi.status();
        a.stationStatus=status; lastResult=status;
        if(status==WL_CONNECTED && uint32_t(WiFi.localIP()))return true;
        timedOut=!stopPending;
        recording=false;
        if(!stopAssociation())beginFailed=true;
        return false;
    };
    if(channel>0) {
        if(attempt(true))return true;
        if(stopPending||automaticAttempt||connectOutstanding)return false;
    }
    if(attempt(false))return true;
    return false;
}

enum class Scan { Idle, Running, Done };
std::atomic<Scan> scan{Scan::Idle};
int scanCount;
int strongest;

NetworkList networks;
bool profileOnly = false;
bool haveList = false;

String networkPage(unsigned page)
{
    if (!haveList) return "[Wi-Fi] Run scan first.\n";
    if (!networks.size()) return "[Wi-Fi] No named networks seen.\n";
    if (!page || page > networks.pages())
        return String("[Wi-Fi] Use nets 1 through ") + networks.pages() + "\n";
    String out = String("[Wi-Fi] ") + networks.size() + " names | page " + page + "/" + networks.pages() + " | * profile\n";
    unsigned start = (page-1)*NetworkList::pageSize;
    for (unsigned i=start; i<networks.size() && i<start+NetworkList::pageSize; ++i) {
        const auto &row = networks[i];
        out += std::strcmp(row.name, active.ssid)==0 ? "* " : "  ";
        out += String(row.signal) + " dBm  ";
        for (const char *p=row.name; *p; ++p) {
            unsigned char c = *p;
            if (c >= 32 && c <= 126 && c != 92) out += char(c);
            else {
                char hex[5];
                snprintf(hex,sizeof(hex),"\\x%02X",unsigned(c));
                out += hex;
            }
        }
        out += "\n";
    }
    if (page < networks.pages()) out += String("Next: nets ") + (page+1) + "\n";
    if (scanCount>256) out += "Limited to first 256 results.\n";
    return out;
}

void scanTask(void *)
{
    networks.reset();
    if(!ensureStation()) {
        scanCount=-2; strongest=-1000; scan=Scan::Done;
        vTaskDelete(nullptr); return;
    }
    const char *filter = profileOnly && active.ssid[0] ? active.ssid : nullptr;
    scanCount = WiFi.scanNetworks(false, false, true, 300, 0, filter);
    strongest = -1000;
    for (int i=0; i<scanCount && i<=255; ++i) {
        const String name = WiFi.SSID(i);
        const int signal = WiFi.RSSI(i);
        if (active.ssid[0] && name == active.ssid && signal > strongest) strongest = signal;
        if (!profileOnly) networks.add(name.c_str(),signal);
    }
    if (scanCount >= 0) WiFi.scanDelete();
    networks.sort();
    scan = Scan::Done;
    vTaskDelete(nullptr);
}

void wifiTask(void *)
{
    if (state == State::Connecting) {
        state = connectStation(active.ssid, active.password, 22000) ? State::Connected : State::Failed;
    } else {
        state = stopAssociation() ? State::Idle : State::DisconnectFailed;
    }
    vTaskDelete(nullptr);
}
}

void wifiLoadProfile()
{
    fallback();
    const bool builtinValid = valid(active);
    Preferences prefs;
    if (!prefs.begin(storeName, true)) return;
    Profile stored{};
    const bool savedValid =
        prefs.getBytesLength(storeKey) == sizeof(stored) &&
        prefs.getBytes(storeKey, &stored, sizeof(stored)) == sizeof(stored) &&
        valid(stored);
    prefs.end();
    // Keyboard save wins over the image. forget removes it and fallback()
    // returns to the compiled profile, when one was built in.
    if (wifiProfilePick(builtinValid, savedValid) == 2) {
        active = stored;
        source = Source::Saved;
    }
}

bool wifiCanChangeProfile()
{
    const State s = state.load();
    return !stopPending && scan == Scan::Idle && (s == State::Idle || s == State::Failed);
}

static void resetEvidence()
{
    recording = false;
    attempted = false;
    state = reportedState = State::Idle;
    lastScan = "[Wi-Fi] Scan not run for this profile\n";
    haveList = false;
    networks.reset();
}

String wifiUseTemporary(const char *ssid, const char *password)
{
    if (!wifiCanChangeProfile()) return "[Wi-Fi] Busy. Disconnect first.\n";
    if (!ssid || !password || !*ssid || strlen(ssid)>32 || strlen(password)<8 || strlen(password)>63)
        return "[Wi-Fi] Invalid entry. Profile unchanged. Use setup again.\n";
    bootPending=false; bootCycle=false; reconnectAllowed=false; reconnectWaiting=false;
    active = {};
    strcpy(active.ssid, ssid);
    strcpy(active.password, password);
    source = Source::Temporary;
    resetEvidence();
    return "[Wi-Fi] Temporary profile ready. Use c, then save after connection.\n";
}

static String profileInfo()
{
    if (!active.ssid[0]) return "[Wi-Fi] No local SSID configured\n";
    const char *kind = source == Source::Temporary ? "temporary" :
                       source == Source::Saved ? "saved" : "built-in";
    return String("[Wi-Fi] Local SSID configured (") + kind + ")\n";
}

static String manageProfile(const String &verb, const String &args)
{
    if (verb == "profile") return profileInfo();
    if (verb == "save") {
        if (args.length()) return "Usage: save\n";
        if (source != Source::Temporary) return "[Wi-Fi] No temporary profile.\n";
        if (scan != Scan::Idle || state != State::Connected || WiFi.status() != WL_CONNECTED ||
            WiFi.SSID() != active.ssid || !uint32_t(WiFi.localIP()))
            return "[Wi-Fi] Connect this profile and obtain an IP before saving.\n";
        Preferences prefs;
        if (!prefs.begin(storeName,false)) return "[Wi-Fi] Storage unavailable.\n";
        bool ok = prefs.putBytes(storeKey,&active,sizeof(active)) == sizeof(active);
        prefs.end();
        if (!ok) return "[Wi-Fi] Save failed. Temporary profile still active.\n";
        source = Source::Saved;
        return "[Wi-Fi] Saved to device flash.\n";
    }
    if (!wifiCanChangeProfile()) return "[Wi-Fi] Finish scan or disconnect with d first.\n";
    bootPending=false;bootCycle=false;reconnectAllowed=false;reconnectWaiting=false;
    if (verb == "forget") {
        if (!args.equalsIgnoreCase("confirm")) return "Use forget confirm to remove the saved profile.\n";
        Preferences prefs;
        if (!prefs.begin(storeName,false)) return "[Wi-Fi] Storage unavailable.\n";
        bool ok = !prefs.isKey(storeKey) || prefs.remove(storeKey);
        prefs.end();
        if (!ok) return "[Wi-Fi] Could not remove saved profile.\n";
        fallback();
    } else {
        wifiLoadProfile();
    }
    resetEvidence();
    return profileInfo();
}

static String stationSummary()
{
    switch (state.load()) {
        case State::Idle: return staResident ? "[Wi-Fi] Disconnected; hosted STA ready\n" : "[Wi-Fi] Disconnected\n";
        case State::Connecting: return "[Wi-Fi] Connecting via hosted C6...\n";
        case State::Connected:
            if (WiFi.status() != WL_CONNECTED) return "[Wi-Fi] Link dropped\n";
            return String("[Wi-Fi] Connected, IP ") + WiFi.localIP().toString() + "\n";
        case State::Failed:
            if(staInitAttempted&&!staResident) return "[Wi-Fi] Hosted STA unavailable; cold reboot, not SDIO reinitialization\n";
            return String("[Wi-Fi] Connection failed, status ") + lastResult.load() + "\n"
                + (beginFailed ? "[Wi-Fi] Station start or connect request failed\n" :
                   timedOut ? "[Wi-Fi] Association/IP attempts exhausted\n" : "");
        case State::Disconnecting: return "[Wi-Fi] Disconnecting...\n";
        case State::DisconnectFailed: return "[Wi-Fi] Disconnect failed\n";
    }
    return "";
}

String wifiStationStatus()
{
    String summary = stationSummary();
    if (state == State::Failed || (state == State::Connected && WiFi.status() != WL_CONNECTED))
        summary += evidence();
    return summary;
}

static String startBootJoin() {
    startingAuto=true;
    String result;
    wifiStationCommand("connect","",result);
    startingAuto=false;
    return result;
}

String wifiStationUpdate()
{
    // Invoked by the existing main loop after display and terminal init.
    // One bounded boot cycle, no operator action and no auto retry storm.
    if(bootPending && millis()>=1500 && state==State::Idle && scan==Scan::Idle) {
        bootPending=false;
        if(valid(active)) {
            bootCycle=true;
            return "[Wi-Fi] Automatic join: primary profile\n"+startBootJoin();
        }
    }
    if (stopPending) {
        if (scan == Scan::Running || state == State::Connecting) return "";
        if (scan == Scan::Done) {
            scan = Scan::Idle;
            haveList = false;
            lastScan = "[Wi-Fi] Scan discarded on stop\n";
        }
        stopPending = false;
        String result;
        wifiStationCommand("disconnect", "", result);
        return result;
    }
    if (scan == Scan::Done) {
        scan = Scan::Idle;
        if (scanCount < 0) lastScan = String("[Wi-Fi] Scan failed, rc=") + scanCount + "\n";
        else if (!active.ssid[0]) lastScan = String("[Wi-Fi] Visible access points: ") + scanCount + " (no local profile)\n";
        else if (strongest == -1000) lastScan = "[Wi-Fi] Configured network not seen\n";
        else lastScan = String("[Wi-Fi] Configured network visible, strongest signal ") + strongest + " dBm\n";
        haveList = !profileOnly && scanCount >= 0;
        return haveList ? lastScan + networkPage(1) : lastScan;
    }
    const State current = state.load();
    // Never start a second worker or reinitialize a failed hosted STA. With a
    // stable profile, retry a failed/dropped connection after a 30 s quiet period.
    const bool retryEligible = reconnectAllowed && !bootPending && !bootCycle &&
        !stopPending && scan==Scan::Idle && valid(active) &&
        (!staInitAttempted || staResident) &&
        (current==State::Idle || current==State::Failed ||
         (current==State::Connected && WiFi.status()!=WL_CONNECTED));
    if(!retryEligible) reconnectWaiting=false;
    else if(!reconnectWaiting) { reconnectWaiting=true; reconnectSince=millis(); }
    else if(uint32_t(millis()-reconnectSince)>=reconnectDelayMs) {
        reconnectWaiting=false;
        return "[Wi-Fi] Scheduled reconnect\n"+startBootJoin();
    }
    if (current == reportedState) return "";
    reportedState=current;
    String result=wifiStationStatus();
    if(current==State::Connected) bootCycle=false;
    if(current==State::Failed && bootCycle) {
        // Keep previous attempt output before changing active profile.
        // Console owns profile mutation; previous worker has finished.
        if(staResident && !connectOutstanding && !stopPending) {
            while(bootAlternateIndex<alternateCount) {
                const auto &p=bootAlternates[bootAlternateIndex++];
                if(!valid(p))continue;
                active=p;source=Source::BuiltIn;
                result+="[Wi-Fi] Automatic join: configured fallback "+String(bootAlternateIndex)+"\n";
                return result+startBootJoin();
            }
        }
        bootCycle=false;
        result+="[Wi-Fi] Automatic join finished; no connected profile\n";
    }
    return result;
}

bool wifiStationCommand(const String &verb, const String &args, String &output)
{
    if (verb=="profile" || verb=="save" || verb=="restore" || verb=="forget") {
        output = manageProfile(verb,args);
        return true;
    }
    if (verb == "diag" || verb == "diagnostics") {
        output = profileInfo();
        output += scan == Scan::Idle ? lastScan : String("[Wi-Fi] Scan pending\n");
        output += stationSummary();
        output += evidence();
        return true;
    }
    if (verb == "status") {
        output = wifiStationStatus();
        return true;
    }
    if (verb == "nets" || verb == "networks") {
        if (scan != Scan::Idle) output = "[Wi-Fi] Scan in progress\n";
        else if (args.length() > 2 || (args.length() && args != String(args.toInt())))
            output = "Usage: nets [page]\n";
        else output = networkPage(args.length() ? args.toInt() : 1);
        return true;
    }
    const bool stopping = verb == "disconnect" || verb == "stop";
    if (verb != "connect" && !stopping && verb != "scan") return false;
    if (stopping && args.length()) {
        output = "[Wi-Fi] Use stop or d without arguments.\n";
        return true;
    }
    if(stopping) {bootPending=false;bootCycle=false;reconnectAllowed=false;reconnectWaiting=false;}
    if (stopPending || (stopping && (scan != Scan::Idle || state == State::Connecting))) {
        stopPending = true;
        output = "[Wi-Fi] Stop requested. Waiting for radio worker.\n";
        return true;
    }
    if (verb == "scan" && args.length() && !args.equalsIgnoreCase("profile") && !args.equalsIgnoreCase("all")) {
        output = "[Wi-Fi] Use scan or scan profile. For BLE use m 13.\n";
        return true;
    }
    if (scan != Scan::Idle) {
        output = "[Wi-Fi] Scan in progress\n";
        return true;
    }
    if (verb == "scan") {
        if (state == State::Connecting || state == State::Disconnecting) {
            output = "[Wi-Fi] Wait for the current operation to finish\n";
            return true;
        }
        bootPending=false;bootCycle=false;reconnectAllowed=false;reconnectWaiting=false;
        profileOnly = args.equalsIgnoreCase("profile");
        scan = Scan::Running;
        if (xTaskCreate(scanTask, "wifi-scan", 6144, nullptr, 1, nullptr) != pdPASS) {
            scan = Scan::Idle;
            output = "[Wi-Fi] Could not start scan worker\n";
        } else {
            output = "[Wi-Fi] Passive scan started\n";
        }
        return true;
    }

    const bool connecting = verb == "connect";
    if (connecting && !active.ssid[0]) {
        output = "[Wi-Fi] No local Wi-Fi profile configured. Type setup, enter SSID and password on touchscreen, then c.\n";
        return true;
    }
    if (connecting && args.length() && args != active.ssid) {
        output = "[Wi-Fi] Use c alone. To change networks type setup. Never enter a password after c.\n";
        return true;
    }

    const State previous = state.load();
    if (previous == State::Connecting || previous == State::Disconnecting) {
        output = "[Wi-Fi] An operation is already running\n";
        return true;
    }
    if (connecting && previous == State::Connected && WiFi.status() == WL_CONNECTED) {
        output = wifiStationStatus();
        return true;
    }

    if(connecting && !startingAuto) {bootPending=false;bootCycle=false;reconnectAllowed=true;reconnectWaiting=false;}
    if(connecting) automaticAttempt=startingAuto;
    if (connecting && !observing) observing = WiFi.onEvent(stationEvent) != 0;
    const State pending = connecting ? State::Connecting : State::Disconnecting;
    if (connecting) {
        recording = false;
        reason = -1;
        associated = false;
        gotIP = false;
        timedOut = false;
        beginFailed = false;
        attempted = true;
    }
    state = pending;
    if (xTaskCreate(wifiTask, "wifi-sta", 6144, nullptr, 1, nullptr) != pdPASS) {
        state = connecting ? State::Idle : previous;
        if (connecting) attempted = false;
        if(startingAuto) bootCycle=false;
        output = "[Wi-Fi] Could not start worker\n";
        return true;
    }

    reportedState = pending;
    output = connecting ? "[Wi-Fi] Connecting via hosted C6...\n" : "[Wi-Fi] Disconnecting...\n";
    return true;
}

void wifiStationCancelBootJoin() {bootPending=false;bootCycle=false;reconnectAllowed=false;reconnectWaiting=false;}
