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

// A slow edge may cross the threshold many times in the ADC noise. Refine the two
// selected crossings on a centred moving average. Keep the original samples for replay.
bool refine(const FrameView &frame, unsigned channel, uint32_t first, uint32_t last, double middle,
            uint32_t radius, double edge, double &result) {
    const uint32_t centre = uint32_t(edge);
    const uint32_t reach = 4 * radius;
    if (centre < first + reach + radius || centre + reach + radius > last) return false;
    const uint32_t left = centre - reach;
    auto add = frame.cursor(Channel(channel), left - radius);
    auto remove = add;
    const uint32_t width = 2 * radius + 1;
    const double threshold = middle * width;
    int32_t sum = 0;
    int16_t code;
    for (uint32_t i = 0; i < width; ++i) {
        if (!add.next(code)) return false;
        sum += code;
    }
    double best = reach + 1;
    for (uint32_t i = left; i < centre + reach; ++i) {
        const int32_t previous = sum;
        int16_t old;
        if (!add.next(code) || !remove.next(old)) return false;
        sum += code - old;
        if (previous <= threshold && sum > threshold) {
            const double x = i + (threshold - previous) / (sum - previous);
            const double distance = std::fabs(x - edge);
            if (distance < best) { best = distance; result = x; }
        }
    }
    return best <= reach;
}

// Search from the longest table down. Prefer detail once the repeat rate is within 0.05%.
// At low rates a whole S/s matters. At high rates a whole generator clock tick matters.
bool timing(const CloneRequest &r, CloneResult &out, unsigned limit) {
    double best = 1;
    for (unsigned n = limit; n >= r.minimumPoints; --n) {
        double rate = std::round(n / out.seconds);
        if (rate < 1) break;
        if (r.sampleClock && rate * 65536 >= r.sampleClock) {
            // Both a single timer period and the serial generator use the nearer frequency.
            const double divisor = std::max(1.0, std::floor(r.sampleClock / rate));
            const double upper = r.sampleClock / divisor, lower = r.sampleClock / (divisor + 1);
            rate = std::round(upper - rate <= rate - lower ? upper : lower);
        }
        if (rate > r.maximumRate) continue;
        const double error = std::fabs(rate * out.seconds / n - 1);
        if (error < best) {
            best = error;
            out.points = n;
            out.rate = uint32_t(rate);
            out.repeatHz = rate / n;
            if (error <= 0.0005) break;
        }
    }
    return out.points != 0;
}
} // namespace

bool WaveformClone::period(const FrameView &frame, unsigned channel, double first, double last, double &start, double &end, bool *flat) {
    if (flat) *flat = false;
    const uint32_t samples = frame.metadata().samples;
    if (!frame.valid() || samples < 4 || channel > 1 || !std::isfinite(first) || !std::isfinite(last) || first >= last) return false;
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
        if (code < middle - band) { armed = true; pending = -1; }
        if (i > a) {
            if (armed && previous <= middle && code > middle) pending = double(i - 1) + (middle - previous) / double(code - previous);
            if (armed && pending >= 0 && code > middle + band) { // A rising crossing, confirmed past the band.
                armed = false;
                if (pending > last) break;
                if (pending >= first && have && pending - last_ >= 2) {
                    const double distance = std::fabs((last_ + pending) / 2 - centre);
                    if (!found || distance < bestDistance) { start = last_; end = pending; bestDistance = distance; found = true; }
                    else if (found && (last_ + pending) / 2 > centre) break; // Past the middle and moving away.
                }
                last_ = pending; have = pending >= first; pending = -1;
            }
        }
        previous = code;
    }
    if (!found) return false;
    // Average about 1/32 of a cycle. Short records and edges near the window
    // boundary keep the original pair so both cuts always use the same filter.
    const uint32_t radius = uint32_t(end - start) / 64;
    double left, right;
    if (radius >= 32 && refine(frame, channel, a, b, middle, radius, start, left) &&
        refine(frame, channel, a, b, middle, radius, end, right)) {
        start = left;
        end = right;
    }
    return true;
}

CloneResult WaveformClone::make(const FrameView &frame, const CloneRequest &r, uint16_t *codes) {
    CloneResult out;
    const auto &m = frame.metadata();
    if (m.rolling) { out.status = Status::Rolling; return out; } // Roll: no record to cut from.
    if (!frame.valid() || m.samples < 2 || !codes) return out;
    if (r.channel > 1 || !m.channels[r.channel].enabled || (r.channel && m.layout == Layout::InterleavedCh1)) { out.status = Status::ChannelOff; return out; }
    const double fs = m.samplesPerSecond.value();
    if (!(fs > 0) || !std::isfinite(fs) || !std::isfinite(r.first) || !std::isfinite(r.last) ||
        r.minimumPoints < 2 || r.minimumPoints > r.maximumPoints) return out;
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
    const double fastest = std::floor(double(r.maximumRate) * length / fs);
    if (n > fastest) n = unsigned(std::max(0.0, fastest));
    if (n < r.minimumPoints) { out.status = Status::TooFast; return out; }
    if (!timing(r, out, n)) { out.status = Status::TooSlow; return out; }
    n = out.points;
    const double share = length / n;
    auto cursor = frame.cursor(Channel(r.channel), uint32_t(first));
    uint32_t index = uint32_t(first);
    if (share >= 1) {
        // Each sample belongs to exactly one half-open bin. Never mix the next cycle into the last bin.
        int16_t code;
        if (index < first) { if (!cursor.next(code)) return {}; ++index; }
        for (unsigned k = 0; k < n; ++k) {
            const double to = k + 1 == n ? last : first + share * (k + 1);
            const uint32_t from = index;
            int64_t sum = 0;
            while (index < to) {
                if (!cursor.next(code)) return {};
                sum += code;
                ++index;
            }
            if (from == index) return {};
            codes[k] = uint16_t(int16_t(std::lround(double(sum) / (index - from))));
        }
    } else {
        // The module may need more points than the selection contains. Stream a sliding pair.
        int16_t left, right;
        if (!cursor.next(left) || !cursor.next(right)) return {};
        for (unsigned k = 0; k < n; ++k) {
            const double t = first + share * k;
            if (t >= index + 1) {
                left = right;
                if (!cursor.next(right)) return {};
                ++index;
            }
            codes[k] = uint16_t(int16_t(std::lround(left + (right - left) * (t - index))));
        }
    }
    // The codes so far are ADC codes (signed): their range, then the generator's 0..4095.
    int low = 32767, high = -32768;
    for (unsigned k = 0; k < n; ++k) { const int c = int16_t(codes[k]); low = std::min(low, c); high = std::max(high, c); }
    out.low = int16_t(low); out.high = int16_t(high);
    if (high - low < 2) { out.status = Status::Flat; return out; }
    const double gain = double(MaximumCode) / (high - low);
    for (unsigned k = 0; k < n; ++k) codes[k] = uint16_t(std::lround((int16_t(codes[k]) - low) * gain));
    scale(codes, codes, n, r.levelPercent, r.invert);
    out.status = Status::Ok;
    return out;
}
void WaveformClone::scale(const uint16_t *input, uint16_t *output, unsigned count, unsigned level, bool invert) {
    const unsigned percent = std::clamp(level, 1u, 100u);
    const unsigned bias = MaximumCode * (100 - percent);
    for (unsigned k = 0; k < count; ++k) {
        const unsigned code = invert ? MaximumCode - input[k] : input[k];
        output[k] = uint16_t((2 * percent * code + bias + 100) / 200);
    }
}
} // namespace openosc::scope
