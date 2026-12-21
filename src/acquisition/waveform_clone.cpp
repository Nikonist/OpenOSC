#include "openosc/acquisition/waveform_clone.hpp"
#include <algorithm>
#include <cmath>

namespace openosc::scope {
namespace {
using Status = CloneResult::Status;
bool range(const FrameView &frame, unsigned channel, uint32_t first, uint32_t last, int &low, int &high) {
    auto cursor = frame.cursor(Channel(channel), first);
    low = 32767; high = -32768;
    int16_t code;
    for (uint32_t i = first; i <= last && cursor.next(code); ++i) { low = std::min<int>(low, code); high = std::max<int>(high, code); }
    return low <= high;
}
} // namespace

bool WaveformClone::period(const FrameView &frame, unsigned channel, double first, double last, double &start, double &end, bool *flat) {
    if (flat) *flat = false;
    const uint32_t samples = frame.metadata().samples;
    if (!frame.valid() || samples < 4) return false;
    const uint32_t a = uint32_t(std::clamp(std::floor(first), 0.0, double(samples - 1)));
    const uint32_t b = uint32_t(std::clamp(std::ceil(last), 0.0, double(samples - 1)));
    if (b <= a + 2) return false;
    int low, high;
    if (!range(frame, channel, a, b, low, high)) return false;
    if (high - low < 6) { if (flat) *flat = true; return false; } // Under a few codes: no edges to find.
    const double middle = (low + high) / 2.0, band = (high - low) / 10.0;
    const double centre = (first + last) / 2;
    auto cursor = frame.cursor(Channel(channel), a);
    int16_t code, previous = 0;
    bool armed = false, have = false, found = false;
    double pending = -1, last_ = -1, bestDistance = 0;
    for (uint32_t i = a; i <= b && cursor.next(code); ++i) {
        if (i > a) {
            if (code < middle - band) { armed = true; pending = -1; }
            if (armed && previous <= middle && code > middle) pending = double(i - 1) + (middle - previous) / double(code - previous);
            if (armed && pending >= 0 && code > middle + band) { // A rising crossing, confirmed past the band.
                if (have) {
                    const double distance = std::fabs((last_ + pending) / 2 - centre);
                    if (!found || distance < bestDistance) { start = last_; end = pending; bestDistance = distance; found = true; }
                    else if (found && (last_ + pending) / 2 > centre) break; // Past the middle and moving away.
                }
                last_ = pending; have = true; armed = false; pending = -1;
            }
        }
        previous = code;
    }
    return found && end - start >= 2;
}

CloneResult WaveformClone::make(const FrameView &frame, const CloneRequest &r, uint16_t *codes) {
    CloneResult out;
    const auto &m = frame.metadata();
    if (m.rolling) { out.status = Status::Rolling; return out; } // Roll: no record to cut from.
    if (!frame.valid() || m.samples < 2 || !codes) return out;
    if (r.channel > 1 || !m.channels[r.channel].enabled || (r.channel && m.layout == Layout::InterleavedCh1)) { out.status = Status::ChannelOff; return out; }
    const double fs = m.samplesPerSecond.value();
    if (!(fs > 0)) return out;
    const double top = double(m.samples - 1);
    double first = std::clamp(std::min(r.first, r.last), 0.0, top), last = std::clamp(std::max(r.first, r.last), 0.0, top);
    if (r.section == CloneRequest::Section::Period) {
        bool flat = false;
        if (!period(frame, r.channel, first, last, first, last, &flat)) { out.status = flat ? Status::Flat : Status::NoPeriod; return out; }
    }
    const double length = last - first;
    if (length < 1) { out.status = Status::TooShort; return out; }
    out.start = first; out.end = last; out.seconds = length / fs;
    // Points: as many as the generator holds and the part has samples, fewer when the rate would be too high.
    unsigned n = unsigned(std::min<double>(r.maximumPoints, std::floor(length)));
    n = std::max(n, r.minimumPoints);
    const double fastest = std::floor(double(r.maximumRate) * out.seconds);
    if (n > fastest) n = unsigned(std::max(0.0, fastest));
    if (n < r.minimumPoints) { out.status = Status::TooFast; return out; }
    const double rate = std::round(n / out.seconds);
    if (rate < 1) { out.status = Status::TooSlow; return out; }
    // Each point the mean of the samples in its share of the part; under one sample a share, interpolated.
    const double share = length / n;
    if (share >= 1) {
        auto cursor = frame.cursor(Channel(r.channel), uint32_t(std::floor(first)));
        int16_t code;
        uint32_t index = uint32_t(std::floor(first));
        for (unsigned k = 0; k < n; ++k) {
            const double to = first + share * (k + 1);
            long sum = 0; unsigned count = 0;
            while (index < to || (k == n - 1 && index <= uint32_t(last))) {
                if (!cursor.next(code)) break;
                if (index >= first) { sum += code; ++count; }
                ++index;
            }
            codes[k] = uint16_t(int16_t(count ? std::lround(double(sum) / count) : (k ? int16_t(codes[k - 1]) : 0)));
        }
    } else {
        int16_t window[40];
        const uint32_t a = uint32_t(std::floor(first)), b = std::min<uint32_t>(uint32_t(std::ceil(last)), m.samples - 1);
        if (b - a + 1 > 40) { out.status = Status::TooShort; return out; }
        auto cursor = frame.cursor(Channel(r.channel), a);
        for (uint32_t i = a; i <= b; ++i) if (!cursor.next(window[i - a])) return out;
        for (unsigned k = 0; k < n; ++k) {
            const double t = first + share * k - a;
            const unsigned i = std::min<unsigned>(unsigned(t), b - a);
            const double f = t - i;
            const double v = i + 1 <= b - a ? window[i] + (window[i + 1] - window[i]) * f : window[i];
            codes[k] = uint16_t(int16_t(std::lround(v)));
        }
    }
    // The codes so far are ADC codes (signed): their range, then the generator's 0..4095.
    int low = 32767, high = -32768;
    for (unsigned k = 0; k < n; ++k) { const int c = int16_t(codes[k]); low = std::min(low, c); high = std::max(high, c); }
    out.low = int16_t(low); out.high = int16_t(high);
    if (high - low < 2) { out.status = Status::Flat; return out; }
    const double scale = MaximumCode * std::clamp<unsigned>(r.levelPercent, 1, 100) / 100.0 / (high - low);
    for (unsigned k = 0; k < n; ++k) {
        double v = (int16_t(codes[k]) - (low + high) / 2.0) * scale;
        if (r.invert) v = -v;
        codes[k] = uint16_t(std::clamp<long>(std::lround(MaximumCode / 2.0 + v), 0, MaximumCode));
    }
    out.points = n; out.rate = uint32_t(rate); out.repeatHz = rate / n;
    out.status = Status::Ok;
    return out;
}
} // namespace openosc::scope
