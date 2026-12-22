#pragma once
#include "http_fields.hpp"
#include "roaming_settings.hpp"

namespace openosc::companion::web {
inline bool roamingForm(const char *form, RoamingSettings &settings) {
    char dbm[4];
    uint32_t enabled, threshold, gain, delay, interval;
    if (!number(form, "enabled", enabled, 1) ||
        !field(form, "threshold", dbm, sizeof dbm) || dbm[0] != '-' ||
        !decimal(dbm + 1, threshold, -RoamingSettings::Threshold.min) ||
        !number(form, "gain", gain, RoamingSettings::Gain.max) ||
        !number(form, "delay", delay, RoamingSettings::Delay.max) ||
        !number(form, "interval", interval, RoamingSettings::Interval.max)) return false;
    settings = {bool(enabled), -int(threshold), int(gain), int(delay), int(interval)};
    return settings.valid();
}
}
