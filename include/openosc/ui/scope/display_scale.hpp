#pragma once
#include "openosc/ui/scope/viewport.hpp"
#include "openosc/data/decimal.hpp"
#include "openosc/ui/scope/format.hpp"
#include <cstdio>

namespace openosc::plot {
// What one division of the plot stands for, including the probe, digital gain and zoom.
struct ChannelScale {
    double perDivision = 0;
    const char *unit = "V";
};
class DisplayScale {
public:
    static double nominalMillivolts(const scope::ChannelMetadata &metadata) {
        return double(metadata.millivoltsPerDivision) * metadata.probeNumerator / metadata.probeDenominator;
    }
    static ChannelScale channel(const scope::ChannelMetadata &metadata, const ChannelOptions &options) {
        if (!metadata.calibrated) return {3200.0 / options.gainPercent, "cnt"};
        const double millivolts = Axis::held(metadata, options) ? options.heldMillivoltsAtTip : nominalMillivolts(metadata);
        return {millivolts / (10.0 * options.gainPercent), metadata.unit()};
    }
    static double secondsPerDivision(const Viewport &view, const scope::FrameMetadata &metadata) {
        return view.spanQ16 / 65536.0 / metadata.samplesPerSecond.value() / 10;
    }
    static const char *coupling(const scope::ChannelMetadata &metadata) {
        return metadata.coupling == scope::Coupling::Ac ? "AC" : "DC";
    }
    static void probe(const scope::ChannelMetadata &metadata, char *output, size_t capacity) {
        if (metadata.probeKind == scope::ProbeKind::Current &&
            Format::sensitivity(metadata.probeNumerator, metadata.probeDenominator, output, capacity)) return;
        char number[16] = "?"; // The firmware's printf has no floating point.
        Decimal::fraction(uint64_t(metadata.probeNumerator) * 1000 / metadata.probeDenominator, 1000, number, sizeof number, 3);
        std::snprintf(output, capacity, "x%s", number);
    }
    // Whether the next capture's V/div (probe included) differs from the one the record is shown at:
    // its own, or the held V/div it already follows (issue #93).
    static bool voltsPending(const scope::FrameMetadata &record, const Options &options, const scope::FrameMetadata &next, unsigned c) {
        const auto &a = record.channels[c], &b = next.channels[c];
        const auto &o = options.channels[c];
        if (a.probeKind != b.probeKind) return true; // Volts and amperes: never the same scale (GitHub #324).
        if (Axis::held(a, o))
            return o.heldMillivoltsAtTip != float(nominalMillivolts(b));
        return a.millivoltsPerDivision != b.millivoltsPerDivision || a.probeNumerator != b.probeNumerator ||
               a.probeDenominator != b.probeDenominator;
    }
    // HOLD follows the next time/div (#7), except when the record cannot show such a short
    // window. Keep the actual axis and identify the staged preset separately (#628).
    static bool timePending(const scope::FrameMetadata &record, const Options &options, const scope::FrameMetadata &next,
                            const Viewport &view) {
        if (!options.heldTimebaseNs) return record.timebaseNs != next.timebaseNs;
        return options.heldTimebaseNs != next.timebaseNs || view.sampleLimited(record, options);
    }
};
} // namespace openosc::plot
