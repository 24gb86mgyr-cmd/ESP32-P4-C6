// Station connection loop adapted from geo-tp/ESP32-Bit-Pirate v1.9,
// src/Services/WifiService.cpp. See LICENSE-ESP32-Bit-Pirate.
#include "WifiStation.h"
#include "NetworkList.h"

#include <WiFi.h>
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
// Store both fields in one NVS value, so they cannot be updated separately.
struct Profile {
    char ssid[33];
    char password[64];
};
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

// Event callbacks run on the network task. Never touch LVGL or Serial there.
// Freeze the observations before issuing our own disconnect on timeout.
std::atomic<bool> recording{false}, associated{false}, gotIP{false};
std::atomic<int> reason{-1};
std::atomic<bool> beginFailed{false}, timedOut{false};
bool observing = false;
bool attempted = false;
String lastScan = "[Wi-Fi] Scan not run\n";

void stationEvent(arduino_event_id_t id, arduino_event_info_t info)
{
    if (!recording.load()) return;
    if (id == ARDUINO_EVENT_WIFI_STA_CONNECTED) associated = true;
    if (id == ARDUINO_EVENT_WIFI_STA_GOT_IP) gotIP = true;
    if (id == ARDUINO_EVENT_WIFI_STA_DISCONNECTED)
        reason = info.wifi_sta_disconnected.reason;
}

String evidence()
{
    if (!attempted) return "[Wi-Fi] No connection attempt this boot\n";
    if (!observing) return "[Wi-Fi] Event listener unavailable\n";
    String out = "[Wi-Fi] Events since connect: ";
    out += associated ? "associated" : "association unobserved";
    out += gotIP ? ", IP acquired\n" : ", IP unobserved\n";
    const int code = reason.load();
    if (code < 0) return out + "[Wi-Fi] No disconnect reason captured\n";
    const char *name = WiFi.disconnectReasonName(static_cast<wifi_err_reason_t>(code));
    return out + "[Wi-Fi] Last disconnect reason " + code + " " + (name ? name : "UNKNOWN") + "\n";
}

// Reset stale hosted STA state, discover the exact AP, then try directed
// association before falling back to an all-channel WPA2-or-better join.
bool connectStation(const std::string &ssid, const std::string &password, unsigned long timeoutMs)
{
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    if (!WiFi.STA.begin(false)) {
        beginFailed = true;
        lastResult = WL_CONNECT_FAILED;
        return false;
    }
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false);
    delay(350);
    if (stopPending) return false;
    WiFi.setSleep(false);
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    WiFi.setMinSecurity(WIFI_AUTH_WPA2_PSK);
    uint8_t ap[6] = {};
    int32_t channel = 0;
    int32_t best = -1000;
    // Passive discovery matches the verified working manual scanner.
    const int count = WiFi.scanNetworks(false, false, true, 300);
    for (int i = 0; i < count && i < 256; ++i) {
        if (WiFi.SSID(i) != ssid.c_str()) continue;
        const auto auth = WiFi.encryptionType(i);
        if (auth != WIFI_AUTH_WPA2_PSK && auth != WIFI_AUTH_WPA_WPA2_PSK &&
            auth != WIFI_AUTH_WPA3_PSK && auth != WIFI_AUTH_WPA2_WPA3_PSK) continue;
        const int32_t rssi = WiFi.RSSI(i);
        const uint8_t *mac = WiFi.BSSID(i);
        if (mac && rssi > best) {
            best = rssi;
            channel = WiFi.channel(i);
            memcpy(ap, mac, sizeof(ap));
        }
    }
    WiFi.scanDelete();
    if (stopPending) return false;
    const unsigned tries = channel > 0 ? 2 : 1;
    for (unsigned i = 0; i < tries && !stopPending; ++i) {
        const bool directed = channel > 0 && i == 0;
        recording = true;
        // STA.begin above waits for the hosted netif to start before connect.
        const bool started = WiFi.STA.connect(ssid.c_str(), password.c_str(),
                                              directed ? channel : 0,
                                              directed ? ap : nullptr);
        if (started) {
            const unsigned long start = millis();
            while (!stopPending && WiFi.status() != WL_CONNECTED &&
                   millis() - start < timeoutMs) delay(100);
            lastResult = WiFi.status();
            if (WiFi.status() == WL_CONNECTED && uint32_t(WiFi.localIP())) return true;
            timedOut = !stopPending;
        } else {
            beginFailed = true;
            lastResult = WL_CONNECT_FAILED;
        }
        recording = false;
        WiFi.disconnect(false);
        delay(350);
    }
    return false;
}

// Only the console consumes Done, keeping results stable until printed.
enum class Scan { Idle, Running, Done };
std::atomic<Scan> scan{Scan::Idle};
int scanCount;
int strongest;

NetworkList networks;
bool profileOnly = false;
bool haveList = false;

// SSIDs are untrusted input. Escape control bytes, non-ASCII bytes and backslashes
// so no name can inject terminal sequences or masquerade as a second row.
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
    WiFi.persistent(false);
    // scanNetworks enables STA even if connectStation has never run.
    WiFi.setAutoReconnect(false);
    // Adapted from geo-tp v1.9 WifiService::scanDetailedNetworks.
    // Use passive discovery and omit unnamed networks.
    networks.reset();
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
        recording = false;
        // A hosted STA can be retrying even when our profile state is Idle.
        WiFi.setAutoReconnect(false);
        state = WiFi.enableSTA(false) ? State::Idle : State::DisconnectFailed;
    }
    vTaskDelete(nullptr);
}
}

void wifiLoadProfile()
{
    fallback();
    Preferences prefs;
    if (!prefs.begin(storeName, true)) return;
    Profile stored{};
    if (prefs.getBytesLength(storeKey) == sizeof(stored) &&
        prefs.getBytes(storeKey, &stored, sizeof(stored)) == sizeof(stored) && valid(stored)) {
        // An explicitly embedded private image is authoritative on boot.
        // Do not erase existing NVS; a public build can still load it.
        if (!valid(active)) {
            active = stored;
            source = Source::Saved;
        }
    }
    prefs.end();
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
        case State::Idle: return "[Wi-Fi] Disconnected\n";
        case State::Connecting: return "[Wi-Fi] Connecting via hosted C6...\n";
        case State::Connected:
            if (WiFi.status() != WL_CONNECTED) return "[Wi-Fi] Link dropped\n";
            return String("[Wi-Fi] Connected, IP ") + WiFi.localIP().toString() + "\n";
        case State::Failed:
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

String wifiStationUpdate()
{
    // Only the console schedules workers. Never tear down STA underneath
    // a synchronous scan or while begin() is using the hosted transport.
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
    if (current == reportedState) return "";
    reportedState = current;
    return wifiStationStatus();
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
        output = "[Wi-Fi] Could not start worker\n";
        return true;
    }

    reportedState = pending;
    output = connecting ? "[Wi-Fi] Connecting via hosted C6...\n" : "[Wi-Fi] Disconnecting...\n";
    return true;
}
