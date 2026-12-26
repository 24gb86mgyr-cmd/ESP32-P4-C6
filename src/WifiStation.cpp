// Station connection loop adapted from geo-tp/ESP32-Bit-Pirate v1.9,
// src/Services/WifiService.cpp. See LICENSE-ESP32-Bit-Pirate.
#include "WifiStation.h"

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

bool connectStation(const std::string &ssid, const std::string &password, unsigned long timeoutMs)
{
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    if (WiFi.begin(ssid.c_str(), password.c_str()) == WL_CONNECT_FAILED) {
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
        WiFi.disconnect(false);
    }
    return result == WL_CONNECTED;
}

// Only the console consumes Done, keeping results stable until printed.
enum class Scan { Idle, Running, Done };
std::atomic<Scan> scan{Scan::Idle};
int scanCount;
int strongest;

void scanTask(void *)
{
    WiFi.persistent(false);
    scanCount = WiFi.scanNetworks(false, false, true, 300, 0, wifiSsid[0] ? wifiSsid : nullptr);
    strongest = -1000;
    if (wifiSsid[0]) {
        for (int i = 0; i < scanCount && i <= 255; ++i) {
            if (WiFi.SSID(i) == wifiSsid && WiFi.RSSI(i) > strongest)
                strongest = WiFi.RSSI(i);
        }
    }
    if (scanCount >= 0) WiFi.scanDelete();
    scan = Scan::Done;
    vTaskDelete(nullptr);
}

void wifiTask(void *)
{
    if (state == State::Connecting) {
        state = connectStation(wifiSsid, wifiPassword, 15000) ? State::Connected : State::Failed;
    } else {
        state = WiFi.disconnect(false) ? State::Idle : State::DisconnectFailed;
    }
    vTaskDelete(nullptr);
}
}

String wifiStationStatus()
{
    switch (state.load()) {
        case State::Idle: return "[Wi-Fi] Disconnected\n";
        case State::Connecting: return "[Wi-Fi] Connecting via hosted C6...\n";
        case State::Connected:
            if (WiFi.status() != WL_CONNECTED) return "[Wi-Fi] Link dropped\n";
            return String("[Wi-Fi] Connected, IP ") + WiFi.localIP().toString() + "\n";
        case State::Failed:
            return String("[Wi-Fi] Connection failed, status ") + lastResult.load() + "\n";
        case State::Disconnecting: return "[Wi-Fi] Disconnecting...\n";
        case State::DisconnectFailed: return "[Wi-Fi] Disconnect failed\n";
    }
    return "";
}

String wifiStationUpdate()
{
    if (scan == Scan::Done) {
        scan = Scan::Idle;
        if (scanCount < 0) return String("[Wi-Fi] Scan failed, rc=") + scanCount + "\n";
        if (!wifiSsid[0]) return String("[Wi-Fi] Visible access points: ") + scanCount + " (no local profile)\n";
        if (strongest == -1000) return "[Wi-Fi] Configured network not seen\n";
        return String("[Wi-Fi] Configured network visible, strongest signal ") + strongest + " dBm\n";
    }
    const State current = state.load();
    if (current == reportedState) return "";
    reportedState = current;
    return wifiStationStatus();
}

bool wifiStationCommand(const String &verb, const String &args, String &output)
{
    if (verb == "status") {
        output = wifiStationStatus();
        return true;
    }
    if (verb != "connect" && verb != "disconnect" && verb != "scan") return false;
    if (verb == "scan" && args.length()) {
        output = "[Wi-Fi] Use scan without arguments. For BLE use m 13, i, wait for READY, then scan pulse 15.\n";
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

    const State pending = connecting ? State::Connecting : State::Disconnecting;
    state = pending;
    if (xTaskCreate(wifiTask, "wifi-sta", 6144, nullptr, 1, nullptr) != pdPASS) {
        state = previous;
        output = "[Wi-Fi] Could not start worker\n";
        return true;
    }

    reportedState = pending;
    output = connecting ? "[Wi-Fi] Connecting via hosted C6...\n" : "[Wi-Fi] Disconnecting...\n";
    return true;
}
