#pragma once
#include "openosc/acquisition/frame.hpp"
#include <cstddef>
#include <cstdint>

namespace openosc::scope {
// Select a period, the visible time span or a cursor interval from an acquired record.
// Sample positions are fractional. The loop excludes its right endpoint.
struct CloneRequest {
    enum class Section : uint8_t { Period, Screen, Cursors, Count };
    uint8_t channel = 0;
    Section section = Section::Period;
    uint8_t levelPercent = 100; // 25, 50, 75, 100.
    bool invert = false;
    double first = 0, last = 0; // The screen's or the cursors' span, in record points (fractional).
    unsigned minimumPoints = 2, maximumPoints = 1024; // The generator's (ArbitraryLimits).
    uint32_t sampleClock = 0; // Generator ticks/s. Zero for an ideal whole-S/s generator.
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
    // Apply the panel's level and polarity to full-range codes without taking a new record.
    static void scale(const uint16_t *input, uint16_t *output, unsigned count, unsigned level, bool invert);
    // One period inside [first, last]: the pair of consecutive rising crossings whose middle is nearest the
    // span's middle. False without two crossings (or a flat signal: `flat`).
    static bool period(const FrameView &frame, unsigned channel, double first, double last, double &start, double &end, bool *flat = nullptr);
};
} // namespace openosc::scope
