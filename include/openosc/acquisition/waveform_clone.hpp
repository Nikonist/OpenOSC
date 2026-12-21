#pragma once
#include "openosc/acquisition/frame.hpp"
#include <cstddef>
#include <cstdint>

namespace openosc::scope {
// Waveform clone (docs/WAVEFORM_CLONE.md): a part of a scope record turned into an Arbitrary waveform's codes
// (0..4095) and the sample rate that plays it back at the speed it was captured. The part is one period found
// on screen (rising crossings of the middle level, with hysteresis, interpolated between samples so the
// loop closes without a step), the screen, or the time cursors' span. Each output point is the mean of the
// samples it covers (no aliasing of a long part), or the line between two samples when the part has fewer
// samples than the generator's minimum. The levels fill the generator's range (Level: 100 % down to 25 %),
// centred on its middle code, optionally inverted. No LVGL: tested on the host.
struct CloneRequest {
    enum class Section : uint8_t { Period, Screen, Cursors, Count };
    uint8_t channel = 0;
    Section section = Section::Period;
    uint8_t levelPercent = 100; // 25, 50, 75, 100.
    bool invert = false;
    double first = 0, last = 0; // The screen's or the cursors' span, in record points (fractional).
    unsigned minimumPoints = 2, maximumPoints = 1024; // The generator's (ArbitraryLimits).
    uint32_t maximumRate = 6250000;                   // S/s the generator can play at its clock.
};
struct CloneResult {
    enum class Status : uint8_t { Ok, NoRecord, Rolling, ChannelOff, Flat, NoPeriod, TooShort, TooFast, TooSlow };
    Status status = Status::NoRecord;
    double start = 0, end = 0;   // The part, in record points.
    double seconds = 0;          // Its length in time.
    unsigned points = 0;         // Codes written.
    uint32_t rate = 0;           // S/s that play them at the captured speed (whole, as the generator takes).
    double repeatHz = 0;         // rate / points: how often the waveform repeats.
    int16_t low = 0, high = 0;   // The part's lowest and highest code (ADC), after the averaging.
    bool ok() const { return status == Status::Ok; }
};
class WaveformClone {
public:
    static constexpr uint16_t MaximumCode = 4095;
    // `codes`: room for request.maximumPoints.
    static CloneResult make(const FrameView &frame, const CloneRequest &request, uint16_t *codes);
    // One period inside [first, last]: the pair of consecutive rising crossings whose middle is nearest the
    // span's middle. False without two crossings (or a flat signal: `flat`).
    static bool period(const FrameView &frame, unsigned channel, double first, double last, double &start, double &end, bool *flat = nullptr);
};
} // namespace openosc::scope
