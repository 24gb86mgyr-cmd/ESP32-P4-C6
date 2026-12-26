// Station connection loop adapted from geo-tp/ESP32-Bit-Pirate v1.9,
// src/Services/WifiService.cpp. See LICENSE-ESP32-Bit-Pirate.
#include "WifiStation.h"
#include "NetworkList.h"

#include <WiFi.h>
#include <atomic>
#include <string>

#if __has_include("WexpWifiProfile.h")
#include "WexpWifiProfile.h"
#else
static constexpr char wifiSsid[] = "";
static constexpr char wifiPassword[] = "";
#endif

namespace {
enum class State { Idle, Connecting, Connected, Failed, Disconnecting, DisconnectFailed };
std::atomic<State> state{State::Idle};
std::atomic<int> lastResult{WL_IDLE_STATUS};
State reportedState = State::Idle;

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

bool connectStation(const std::string &ssid, const std::string &password, unsigned long timeoutMs)
{
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    recording = true;
    if (WiFi.begin(ssid.c_str(), password.c_str()) == WL_CONNECT_FAILED) {
        recording = false;
        beginFailed = true;
        lastResult = WL_CONNECT_FAILED;
        return false;
    }

    unsigned long startAttemptTime = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startAttemptTime < timeoutMs) {
        delay(100);
    }

    const wl_status_t result = WiFi.status();
    lastResult = result;
    if (result != WL_CONNECTED) {
        recording = false;
        timedOut = true;
        WiFi.disconnect(false);
    }
    return result == WL_CONNECTED;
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
        out += std::strcmp(row.name, wifiSsid)==0 ? "* " : "  ";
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
    // Adapted from geo-tp v1.9 WifiService::scanDetailedNetworks.
    // Use passive discovery and omit unnamed networks.
    networks.reset();
    const char *filter = profileOnly && wifiSsid[0] ? wifiSsid : nullptr;
    scanCount = WiFi.scanNetworks(false, false, true, 300, 0, filter);
    strongest = -1000;
    for (int i=0; i<scanCount && i<=255; ++i) {
        const String name = WiFi.SSID(i);
        const int signal = WiFi.RSSI(i);
        if (wifiSsid[0] && name == wifiSsid && signal > strongest) strongest = signal;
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
        state = connectStation(wifiSsid, wifiPassword, 15000) ? State::Connected : State::Failed;
    } else {
        recording = false;
        state = WiFi.disconnect(false) ? State::Idle : State::DisconnectFailed;
    }
    vTaskDelete(nullptr);
}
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
                   timedOut ? "[Wi-Fi] No connection within 15 seconds\n" : "");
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
    if (scan == Scan::Done) {
        scan = Scan::Idle;
        if (scanCount < 0) lastScan = String("[Wi-Fi] Scan failed, rc=") + scanCount + "\n";
        else if (!wifiSsid[0]) lastScan = String("[Wi-Fi] Visible access points: ") + scanCount + " (no local profile)\n";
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
    if (verb == "diag" || verb == "diagnostics") {
        output = wifiSsid[0] ? "[Wi-Fi] Local SSID configured\n" : "[Wi-Fi] No local SSID configured\n";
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
    if (verb != "connect" && verb != "disconnect" && verb != "scan") return false;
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
    if ((!connecting && args.length()) || (connecting && args.length() && args != wifiSsid)) {
        output = "[Wi-Fi] Use c or c <configured SSID>. Use d to disconnect.\n";
        return true;
    }
    if (connecting && !wifiSsid[0]) {
        output = "[Wi-Fi] No local Wi-Fi profile configured\n";
        return true;
    }

    const State previous = state.load();
    if (previous == State::Connecting || previous == State::Disconnecting) {
        output = "[Wi-Fi] An operation is already running\n";
        return true;
    }
    if ((!connecting && previous == State::Idle) ||
        (connecting && previous == State::Connected && WiFi.status() == WL_CONNECTED)) {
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
