#pragma once
#include "openosc/acquisition/analysis.hpp"
#include "openosc/acquisition/frontend.hpp"
#include "openosc/acquisition/probe_attenuation.hpp"
#include "openosc/acquisition/record_depths.hpp"

namespace openosc {
struct ScopeRequest {
    scope::FrontendSettings frontend;
    scope::TriggerSettings trigger;
    uint64_t timebaseNs = 1000000;
    // Record memory: total 8-bit points of the enabled channels (RecordBudget), not per channel.
    uint32_t recordPoints = scope::RecordBudget::Default;
    // Ratios of ProbeAttenuation's range. 16 bits keep a request at 80 bytes: the Bode session has two in
    // ITCM, which is nearly full.
    uint16_t probeNumerator[2] = {1, 1}, probeDenominator[2] = {1, 1};
    scope::ProbeKind probeKind[2] = {scope::ProbeKind::Voltage, scope::ProbeKind::Voltage}; // In the last padding.
    bool rollAuto=true;
    bool longerRecord = true;
    // A qualified trigger needs a bounded record with the history around its candidate.
    bool rolling() const { return rollAuto && timebaseNs>=200000000 && trigger.mode==scope::TriggerMode::Auto && !trigger.qualified(); }
    unsigned channels() const { return scope::RecordBudget::channels(frontend.enabled[0], frontend.enabled[1]); }
    uint32_t depth() const { return scope::RecordBudget::perChannel(recordPoints, channels()); } // Points per channel.
    // At a fixed timebase, depth beyond the default budget can extend the captured time.
    uint32_t windowPoints() const {
        return longerRecord ? scope::RecordBudget::perChannel(scope::RecordBudget::Default, channels()) : 0;
    }
    // The one channel switch for every caller (panel, SCPI, settings): the record budget stays the
    // same total, the last channel on stays on, and the trigger moves to a channel that remains.
    bool setChannel(unsigned channel, bool on) {
        if (channel > 1 || (!on && frontend.enabled[channel] && !frontend.enabled[channel ^ 1])) return false;
        frontend.enabled[channel] = on;
        followChannels();
        return true;
    }
    // A current probe on `channel`: its readings are amperes, so the voltage-only tools (Bode, gain
    // calibration and match) refuse it.
    bool current(unsigned channel) const { return channel < 2 && probeKind[channel] == scope::ProbeKind::Current; }
    bool voltageOnly() const { return !current(0) && !current(1); } // Both channels: Bode, gain match.
    // The one probe type switch for every caller (panel, SCPI): a ratio that is one of the new type's
    // presets stays; any other becomes its first preset (1:1, or 100 mV/A).
    void setProbeKind(unsigned channel, scope::ProbeKind kind) {
        if (channel > 1 || kind >= scope::ProbeKind::Count) return;
        probeKind[channel] = kind;
        if (scope::ProbeAttenuation::index(kind, probeNumerator[channel], probeDenominator[channel]) == scope::ProbeAttenuation::count(kind)) {
            probeNumerator[channel] = uint16_t(scope::ProbeAttenuation::values(kind)[0]);
            probeDenominator[channel] = 1;
        }
    }
    void followChannels() {
        const unsigned source = unsigned(trigger.channel);
        if (source < 2 && !frontend.enabled[source] && frontend.enabled[source ^ 1]) trigger.channel = scope::Channel(source ^ 1);
    }
    bool same(const ScopeRequest &other) const {
        if (timebaseNs != other.timebaseNs || recordPoints != other.recordPoints || rollAuto!=other.rollAuto ||
            longerRecord != other.longerRecord ||
            trigger != other.trigger) return false;
        for (unsigned c = 0; c < 2; ++c)
            if (frontend.range[c] != other.frontend.range[c] || frontend.position[c] != other.frontend.position[c] ||
                frontend.coupling[c] != other.frontend.coupling[c] || frontend.enabled[c] != other.frontend.enabled[c] ||
                probeNumerator[c] != other.probeNumerator[c] || probeDenominator[c] != other.probeDenominator[c] ||
                probeKind[c] != other.probeKind[c]) return false;
        return true;
    }
};
static_assert(scope::ProbeAttenuation::MaximumNumerator <= UINT16_MAX, "A request holds every probe ratio");
} // namespace openosc
