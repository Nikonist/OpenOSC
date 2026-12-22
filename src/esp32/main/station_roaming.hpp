#pragma once
#include "openosc/companion/signal_levels.hpp"
#include "roaming_settings.hpp"
#include "wifi_settings.hpp"

namespace openosc::companion {
enum class ScanResult : uint8_t { Pending, Success, Failure };

// Runs on the network loop. A background scan owns the driver's list until it is drained,
// even if a manual scan, an update or a new policy has cancelled the decision to roam.
class StationRoaming {
public:
    bool scanning() const { return scan_ != Scan::Idle; }
    bool switching() const { return switching_; }

    void poll(uint32_t now, uint32_t policy, int rssi, char *ssid, ScanResult result) {
        if (policy != settings_.word()) {
            settings_ = RoamingSettings::fromWord(policy);
            resetWeakSignal();
        }
        if (!settings_.enabled || !signalValid(rssi) || rssi >= settings_.threshold) resetWeakSignal();
        else if (!weak_) {
            weak_ = true;
            weakAt_ = now;
        }
        if (scanning()) {
            if (result == ScanResult::Pending && now - scanAt_ < ScanTimeoutMs) return;
            if (result == ScanResult::Pending) esp_wifi_scan_stop();
            if (scan_ == Scan::Search && result == ScanResult::Success) selectTarget(now, ssid);
            esp_wifi_clear_ap_list();
            scan_ = Scan::Idle;
            return;
        }
        if (cooldown_ && now - scanAt_ >= settings_.interval * 1000u) cooldown_ = false;
        if (!weak_ || cooldown_ || switching_ || now - weakAt_ < settings_.delay * 1000u) return;

        // Rate-limit attempts even when no other AP exists or the driver is busy.
        scanAt_ = now;
        cooldown_ = true;
        wifi_ap_record_t current{};
        if (!weakStation(current)) return;
        std::memcpy(source_, current.bssid, sizeof source_);
        wifi_scan_config_t config{};
        config.ssid = reinterpret_cast<uint8_t *>(ssid);
        config.scan_type = WIFI_SCAN_TYPE_ACTIVE;
        if (esp_wifi_scan_start(&config, false) == ESP_OK) scan_ = Scan::Search;
    }

    // Only the first attempt after a deliberate disconnect uses the selected BSSID.
    // Restore normal all-channel selection on any subsequent disconnect, including
    // failure to associate. Wi-Fi driver settings live in RAM.
    bool reconnect(const char *ssid, const char *password) {
        if (!switching_) waiting_ = false;
        if (switching_ || pinned_) {
            wifi_config_t config{};
            stationSettings(config, ssid, password);
            if (switching_) {
                config.sta.scan_method = WIFI_FAST_SCAN;
                config.sta.bssid_set = true;
                std::memcpy(config.sta.bssid, target_, sizeof target_);
                config.sta.channel = channel_;
            }
            switching_ = false;
            if (esp_wifi_set_config(WIFI_IF_STA, &config) != ESP_OK) return false;
            pinned_ = config.sta.bssid_set;
        }
        return esp_wifi_connect() == ESP_OK;
    }

    // A target can associate but never supply an address. Release it for a normal retry.
    bool retryDue(uint32_t now, bool connected) {
        if (!switching_ && connected) waiting_ = false;
        if (!waiting_ || now - switchedAt_ < JoinTimeoutMs) return false;
        waiting_ = switching_ = false;
        if (connected) return false;
        esp_wifi_disconnect();
        return true;
    }

private:
    static constexpr uint32_t ScanTimeoutMs = 12000, JoinTimeoutMs = 20000;
    enum class Scan { Idle, Search, Discard };

    void resetWeakSignal() {
        weak_ = false;
        if (scanning()) scan_ = Scan::Discard;
    }
    bool weakStation(wifi_ap_record_t &current) const {
        return esp_wifi_sta_get_ap_info(&current) == ESP_OK && signalValid(current.rssi) &&
               current.rssi < settings_.threshold;
    }
    void selectTarget(uint32_t now, const char *ssid) {
        wifi_ap_record_t current{}, candidate{};
        if (!weakStation(current) || std::memcmp(source_, current.bssid, sizeof source_)) return;
        // Consume the entire filtered list without allocating an array or imposing
        // the interactive list's display limit.
        int best = current.rssi + settings_.gain - 1;
        bool found = false;
        while (esp_wifi_scan_get_ap_record(&candidate) == ESP_OK) {
            if (!signalValid(candidate.rssi) || candidate.rssi <= best || candidate.authmode != current.authmode ||
                std::strcmp(reinterpret_cast<const char *>(candidate.ssid), ssid) ||
                !std::memcmp(source_, candidate.bssid, sizeof source_)) continue;
            std::memcpy(target_, candidate.bssid, sizeof target_);
            channel_ = candidate.primary;
            best = candidate.rssi;
            found = true;
        }
        if (found && esp_wifi_disconnect() == ESP_OK) {
            switching_ = waiting_ = true;
            switchedAt_ = now;
        }
    }

    RoamingSettings settings_;
    Scan scan_ = Scan::Idle;
    bool weak_ = false, cooldown_ = false, switching_ = false, pinned_ = false, waiting_ = false;
    uint32_t weakAt_ = 0, scanAt_ = 0, switchedAt_ = 0;
    uint8_t source_[6]{}, target_[6]{}, channel_ = 0;
};
}
