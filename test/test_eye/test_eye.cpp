// The eye diagram's fold and statistics (include/openosc/ui/scope/eye.hpp, docs/EYE_DIAGRAM.md) against
// synthetic records: NRZ with known jitter, noise and edge times through a 50 MHz input, a clocked bus,
// UART frames off their bit rate, masks, the history's fade and the bytes it needs. The Scope view's own
// checks are in test/ui_screens.
#include "openosc/ui/scope/eye.hpp"
#include <cmath>
#include <cstring>
#include <memory>
#include <random>
#include <vector>
#include <unity.h>

using namespace openosc;
using namespace openosc::plot;

void setUp() {}
void tearDown() {}

namespace {
constexpr unsigned Width = 300, PlotHeight = 191; // 175 rows of eye and the strip.
alignas(4) uint8_t bytes[76800];
float scratch[EyeHistory::ScratchCount];

struct Signal {
    double rate = 10e6, fs = 280e6, rise = 9e-9, rj = 0.3e-9, noise = 1.5, pj = 0, pjHz = 370e3, dcd = 0, codeLow = -60, codeHigh = 60;
    unsigned bits = 4000;
    uint32_t seed = 1;
    double shift = 0;
    std::vector<uint8_t> pattern; // Empty: PRBS7.
};
std::vector<uint8_t> prbs7(unsigned n) {
    std::vector<uint8_t> out(n);
    unsigned s = 0x5a;
    for (unsigned i = 0; i < n; ++i) { const unsigned b = ((s >> 6) ^ (s >> 5)) & 1; s = ((s << 1) | b) & 0x7f; out[i] = uint8_t(b); }
    return out;
}
// The codes of one channel: Gaussian edges (10-90 % `rise`, the 50 MHz input's 7 ns included by the
// caller), timing jitter and noise, rounded to ADC codes.
std::vector<int16_t> synthesize(const Signal &s, unsigned samples) {
    std::mt19937 rng(s.seed);
    std::normal_distribution<double> gauss(0, 1);
    const auto bits = s.pattern.empty() ? prbs7(s.bits + 8) : s.pattern;
    const double T = 1 / s.rate, sigma = s.rise / 2.563;
    std::vector<double> times, steps;
    for (size_t i = 1; i < bits.size(); ++i) {
        if (bits[i] == bits[i - 1]) continue;
        double t = i * T + s.shift + s.rj * gauss(rng) + s.pj * std::sin(2 * M_PI * s.pjHz * i * T) + (bits[i] ? -s.dcd / 2 : s.dcd / 2);
        times.push_back(t);
        steps.push_back(bits[i] ? s.codeHigh - s.codeLow : s.codeLow - s.codeHigh);
    }
    // Accumulate settled steps and the partial ones.
    std::vector<double> out(samples, bits[0] ? s.codeHigh : s.codeLow);
    size_t settled = 0;
    double base = bits[0] ? s.codeHigh : s.codeLow;
    for (unsigned k = 0; k < samples; ++k) {
        const double t = k / s.fs;
        while (settled < times.size() && times[settled] < t - 6 * sigma) base += steps[settled++];
        double value = base;
        for (size_t e = settled; e < times.size() && times[e] < t + 6 * sigma; ++e)
            value += steps[e] * 0.5 * (1 + std::erf((t - times[e]) / (std::sqrt(2.0) * sigma)));
        out[k] = value + s.noise * gauss(rng);
    }
    std::vector<int16_t> codes(samples);
    for (unsigned k = 0; k < samples; ++k) codes[k] = int16_t(std::clamp(std::lround(out[k]), -128L, 127L));
    return codes;
}
struct Record {
    std::vector<uint16_t> words;
    scope::FrameMetadata metadata;
    const uint16_t *banks[4]{};
    Axis axes[2];
    scope::FrameView view() const { return scope::FrameView(metadata, banks, words.size()); }
    Record(const std::vector<int16_t> &ch1, const std::vector<int16_t> *ch2, double fs) : words(ch1.size()) {
        for (size_t i = 0; i < ch1.size(); ++i)
            words[i] = uint16_t(uint8_t(ch1[i]) | (ch2 ? uint16_t(uint8_t((*ch2)[i])) << 8 : 0));
        metadata.samples = metadata.ring = uint32_t(words.size());
        metadata.samplesPerSecond = {uint32_t(fs), 1};
        metadata.layout = scope::Layout::Linear;
        metadata.timebaseNs = 1000;
        for (auto &c : metadata.channels) { c.enabled = c.calibrated = true; c.voltsPerCode = .025; c.millivoltsPerDivision = 1000; }
        metadata.channels[1].enabled = ch2 != nullptr;
        banks[0] = words.data();
        ChannelOptions options;
        for (unsigned c = 0; c < 2; ++c) axes[c].configure(metadata.channels[c], options, PlotHeight);
    }
};
EyeResult fold(EyeHistory &eye, const Record &r, const EyeOptions &o, unsigned records = 1, EyeStatus *status = nullptr) {
    EyeStatus last = EyeStatus::Waiting;
    for (unsigned i = 0; i < records; ++i) last = eye.add(r.view(), o, r.axes, Width, PlotHeight, scratch, 1000 * i);
    if (status) *status = last;
    return eye.result();
}
unsigned lit(const EyeHistory &eye) {
    const auto p = eye.planes();
    unsigned n = 0;
    for (unsigned y = 0; p.data && y < p.height; ++y) for (unsigned x = 0; x < p.width; ++x) n += p.level(x, y) != 0;
    return n;
}
unsigned levelSum(const EyeHistory &eye) {
    const auto p = eye.planes();
    unsigned n = 0;
    for (unsigned y = 0; p.data && y < p.height; ++y) for (unsigned x = 0; x < p.width; ++x) n += p.level(x, y);
    return n;
}
} // namespace

void test_the_bytes_fit_the_persistence_bitmap() {
    TEST_ASSERT_TRUE(EyeHistory::bytesFor(320, EyeHistory::rows(240)) <= sizeof bytes);
    EyeHistory eye(bytes, sizeof bytes);
    TEST_ASSERT_TRUE(eye.fits(Width, PlotHeight));
    TEST_ASSERT_EQUAL_UINT(175, EyeHistory::rows(PlotHeight));
}
void test_zero_bytes_are_an_empty_eye() {
    std::memset(bytes, 0, sizeof bytes);
    EyeHistory eye(bytes, sizeof bytes);
    TEST_ASSERT_TRUE(eye.empty());
    TEST_ASSERT_EQUAL(EyeStatus::Waiting, eye.result().status);
    TEST_ASSERT_NULL(eye.planes().data);
}
void test_nrz_recovered_clock_measures_rate_levels_jitter_and_edges() {
    std::memset(bytes, 0, sizeof bytes);
    Signal s;
    const Record r(synthesize(s, 65536), nullptr, s.fs);
    EyeHistory eye(bytes, sizeof bytes);
    EyeStatus status;
    const auto e = fold(eye, r, EyeOptions{}, 4, &status);
    TEST_ASSERT_EQUAL(EyeStatus::Locked, status);
    TEST_ASSERT_FLOAT_WITHIN(10e6 * 2e-4, 10e6, e.bitRate);
    TEST_ASSERT_FLOAT_WITHIN(0.1, 28, e.samplesPerUi);
    TEST_ASSERT_TRUE(e.levels);
    TEST_ASSERT_FLOAT_WITHIN(1, 60, e.high);
    TEST_ASSERT_FLOAT_WITHIN(1, -60, e.low);
    TEST_ASSERT_FLOAT_WITHIN(0.6, 1.5, e.sigmaHigh);
    TEST_ASSERT_TRUE(e.height > 100 && e.height < 120);
    TEST_ASSERT_TRUE(e.timing);
    // 0.3 ns RMS injected; the ADC's steps and the edge interpolation add a little.
    TEST_ASSERT_TRUE(e.jitterRms > 0.2e-9 && e.jitterRms < 0.5e-9);
    TEST_ASSERT_TRUE(e.widthUi > 0.94 && e.widthUi < 0.99);
    TEST_ASSERT_TRUE(e.crossing);
    TEST_ASSERT_FLOAT_WITHIN(4, 50, e.crossingPercent);
    TEST_ASSERT_TRUE(e.rise && e.fall);
    TEST_ASSERT_FLOAT_WITHIN(1.5e-9, 9e-9, e.riseTime);
    TEST_ASSERT_FLOAT_WITHIN(1.5e-9, 9e-9, e.fallTime);
    TEST_ASSERT_TRUE(e.q > 20);
    TEST_ASSERT_FALSE(e.beyondBandwidth);
    TEST_ASSERT_TRUE(e.uis > 4 * 2000);
    TEST_ASSERT_TRUE(lit(eye) > 2000);
    TEST_ASSERT_EQUAL_UINT(4, eye.records());
}
void test_a_bit_rate_set_is_used_and_a_wrong_one_refused() {
    std::memset(bytes, 0, sizeof bytes);
    Signal s;
    const Record r(synthesize(s, 65536), nullptr, s.fs);
    EyeHistory eye(bytes, sizeof bytes);
    EyeOptions o;
    o.bitRate = 10000000;
    EyeStatus status;
    TEST_ASSERT_FLOAT_WITHIN(2e3, 10e6, fold(eye, r, o, 1, &status).bitRate);
    TEST_ASSERT_EQUAL(EyeStatus::Locked, status);
    o.bitRate = 12000000;
    fold(eye, r, o, 1, &status);
    TEST_ASSERT_EQUAL(EyeStatus::Unstable, status);
}
void test_statuses_for_signals_it_cannot_fold() {
    std::memset(bytes, 0, sizeof bytes);
    EyeHistory eye(bytes, sizeof bytes);
    EyeStatus status;
    const std::vector<int16_t> flat(65536, 3);
    fold(eye, Record(flat, nullptr, 280e6), EyeOptions{}, 1, &status);
    TEST_ASSERT_EQUAL(EyeStatus::NoSignal, status);
    Signal slow; slow.rate = 9600; slow.bits = 8; // A few bits of a 9600 bit/s line in 234 us.
    fold(eye, Record(synthesize(slow, 65536), nullptr, slow.fs), EyeOptions{}, 1, &status);
    TEST_ASSERT_EQUAL(EyeStatus::FewBits, status);
    Signal fast; fast.rate = 100e6; fast.fs = 140e6; fast.rise = 3e-9; fast.bits = 40000;
    fold(eye, Record(synthesize(fast, 32768), nullptr, fast.fs), EyeOptions{}, 1, &status);
    TEST_ASSERT_TRUE(status == EyeStatus::Undersampled || status == EyeStatus::Unstable);
    EyeOptions clocked; clocked.clock = EyeClock::Rising;
    Signal s;
    fold(eye, Record(synthesize(s, 65536), nullptr, s.fs), clocked, 1, &status);
    TEST_ASSERT_EQUAL(EyeStatus::NoClock, status); // CH2 off.
}
void test_edges_faster_than_the_sampling_are_flagged() {
    std::memset(bytes, 0, sizeof bytes);
    // A 50 kHz square (bits of 10 us) with 20 ns edges at 2 MS/s: every edge falls between two samples.
    Signal square; square.rate = 100e3; square.fs = 2e6; square.rise = 20e-9; square.rj = 0; square.bits = 600;
    square.pattern.resize(square.bits + 8);
    for (size_t i = 0; i < square.pattern.size(); ++i) square.pattern[i] = uint8_t(i & 1);
    EyeHistory eye(bytes, sizeof bytes);
    EyeStatus status;
    auto e = fold(eye, Record(synthesize(square, 65536), nullptr, square.fs), EyeOptions{}, 1, &status);
    TEST_ASSERT_EQUAL(EyeStatus::Locked, status);
    TEST_ASSERT_TRUE(e.edgesUnresolved);
    TEST_ASSERT_TRUE(e.jitterRms < 0.5 / square.fs); // About 0.29 of a sample period: the sampling, not the signal.
    std::memset(bytes, 0, sizeof bytes);
    Signal nrz; // 9 ns edges at 280 MS/s: 2.5 samples an edge.
    e = fold(eye, Record(synthesize(nrz, 65536), nullptr, nrz.fs), EyeOptions{}, 1);
    TEST_ASSERT_FALSE(e.edgesUnresolved);
}
void test_a_signal_gone_clears_the_eye() {
    std::memset(bytes, 0, sizeof bytes);
    Signal s;
    const Record good(synthesize(s, 65536), nullptr, s.fs);
    const std::vector<int16_t> flat(65536, 2);
    const Record none(flat, nullptr, s.fs);
    EyeHistory eye(bytes, sizeof bytes);
    fold(eye, good, EyeOptions{}, 3);
    TEST_ASSERT_EQUAL_UINT(3, eye.records());
    EyeStatus status;
    fold(eye, none, EyeOptions{}, 1, &status); // The probe lifted: the eye starts again at once.
    TEST_ASSERT_EQUAL(EyeStatus::NoSignal, status);
    TEST_ASSERT_TRUE(eye.empty());
    TEST_ASSERT_NULL(eye.planes().data);
    TEST_ASSERT_FALSE(eye.result().levels);
    TEST_ASSERT_EQUAL(EyeStatus::NoSignal, eye.result().status);
    fold(eye, good, EyeOptions{}, 2);
    TEST_ASSERT_EQUAL_UINT(2, eye.records());
    TEST_ASSERT_TRUE(eye.result().levels);
    const EyeOptions set = [] { EyeOptions o; o.bitRate = 12000000; return o; }(); // A rate the edges do not fit.
    fold(eye, good, set, 2, &status);
    TEST_ASSERT_EQUAL(EyeStatus::Unstable, status);
    TEST_ASSERT_FALSE(eye.empty()); // Two unfitting records keep the eye ...
    fold(eye, good, set, 1, &status);
    TEST_ASSERT_TRUE(eye.empty()); // ... the third clears it.
}
void test_beyond_bandwidth_and_phase_gaps_are_flagged() {
    std::memset(bytes, 0, sizeof bytes);
    EyeHistory eye(bytes, sizeof bytes);
    // A clock of exactly 1/14 of the sample rate, no jitter: the data is sampled at 14 phases only.
    Signal data; data.rj = 0; data.noise = 0.3; data.fs = 140e6;
    Signal clock = data; clock.rate = 20e6; clock.bits = 8000; clock.seed = 5;
    clock.pattern.resize(clock.bits + 8);
    for (size_t i = 0; i < clock.pattern.size(); ++i) clock.pattern[i] = uint8_t(i & 1 ? 0 : 1);
    clock.shift = -25e-9;
    const auto ch1 = synthesize(data, 65536), ch2 = synthesize(clock, 65536);
    EyeOptions o; o.clock = EyeClock::Rising;
    EyeStatus status;
    auto e = fold(eye, Record(ch1, &ch2, data.fs), o, 1, &status);
    TEST_ASSERT_EQUAL(EyeStatus::Locked, status);
    TEST_ASSERT_TRUE(e.phaseGaps);
    // The same data with jitter on its own clock: the phases spread.
    std::memset(bytes, 0, sizeof bytes);
    Signal jittery; 
    e = fold(eye, Record(synthesize(jittery, 65536), nullptr, jittery.fs), EyeOptions{}, 1, &status);
    TEST_ASSERT_FALSE(e.phaseGaps);
    std::memset(bytes, 0, sizeof bytes);
    Signal fast; fast.rate = 40e6; fast.rise = 7.5e-9; fast.bits = 20000;
    e = fold(eye, Record(synthesize(fast, 65536), nullptr, fast.fs), EyeOptions{}, 1, &status);
    TEST_ASSERT_TRUE(e.beyondBandwidth);
}
void test_clocked_bus_measures_setup_and_hold() {
    std::memset(bytes, 0, sizeof bytes);
    // SPI mode 0 at 8 MHz, 140 MS/s each: the data changes 30 ns after the falling edge, sampled on the rising one.
    Signal data; data.rate = 8e6; data.fs = 140e6; data.rise = 12e-9; data.rj = 0.5e-9; data.bits = 4000;
    Signal clock = data; clock.rate = 16e6; clock.rise = 7e-9; clock.rj = 0.1e-9; clock.seed = 7; clock.bits = 8000;
    clock.pattern.resize(clock.bits + 8);
    for (size_t i = 0; i < clock.pattern.size(); ++i) clock.pattern[i] = uint8_t(i & 1 ? 0 : 1);
    const double T = 1 / 8e6, tco = 30e-9;
    clock.shift = -T / 2 - tco; // Falling edges tco before each data change; rising edges half a period later.
    const auto ch1 = synthesize(data, 65536), ch2 = synthesize(clock, 65536);
    const Record r(ch1, &ch2, data.fs);
    EyeHistory eye(bytes, sizeof bytes);
    EyeOptions o; o.clock = EyeClock::Rising;
    EyeStatus status;
    const auto e = fold(eye, r, o, 2, &status);
    TEST_ASSERT_EQUAL(EyeStatus::Locked, status);
    TEST_ASSERT_FLOAT_WITHIN(8e6 * 1e-3, 8e6, e.bitRate);
    TEST_ASSERT_TRUE(e.setupHold);
    // Setup T/2 - tco = 32.5 ns, hold T/2 + tco = 92.5 ns, less the worst jitter.
    TEST_ASSERT_FLOAT_WITHIN(3e-9, 31e-9, e.setup);
    TEST_ASSERT_FLOAT_WITHIN(3e-9, 91e-9, e.hold);
    TEST_ASSERT_TRUE(eye.hasClockTrace());
    TEST_ASSERT_TRUE(eye.edgeColumn() > 140 && eye.edgeColumn() < 160);
    TEST_ASSERT_TRUE(e.levels && e.height > 90);
}
void test_uart_frames_and_the_line_rate_against_the_one_set() {
    std::memset(bytes, 0, sizeof bytes);
    // 8N1 frames at 1 Mbit/s nominal sent 2 % fast, idle gaps between them, at 50 MS/s.
    Signal u; u.rate = 1.02e6; u.fs = 50e6; u.rise = 20e-9; u.rj = 2e-9;
    std::mt19937 rng(3);
    for (unsigned f = 0; f < 120; ++f) {
        const unsigned idle = 1 + rng() % 5, byte = rng() & 0xff;
        for (unsigned i = 0; i < idle; ++i) u.pattern.push_back(1);
        u.pattern.push_back(0);
        for (unsigned b = 0; b < 8; ++b) u.pattern.push_back(uint8_t(byte >> b & 1));
        u.pattern.push_back(1);
    }
    u.bits = unsigned(u.pattern.size());
    const Record r(synthesize(u, 65536), nullptr, u.fs);
    EyeHistory eye(bytes, sizeof bytes);
    EyeOptions o; o.clock = EyeClock::Uart; o.bitRate = 1000000;
    EyeStatus status;
    const auto e = fold(eye, r, o, 2, &status);
    TEST_ASSERT_EQUAL(EyeStatus::Locked, status);
    TEST_ASSERT_TRUE(e.baud);
    TEST_ASSERT_FLOAT_WITHIN(0.3, 2.0, e.baudErrorPercent);
    TEST_ASSERT_TRUE(e.levels && e.timing);
    // Auto: the line's own rate, so no error to report.
    std::memset(bytes, 0, sizeof bytes);
    o.bitRate = 0;
    const auto a = fold(eye, r, o, 1, &status);
    TEST_ASSERT_EQUAL(EyeStatus::Locked, status);
    TEST_ASSERT_FALSE(a.baud);
    TEST_ASSERT_FLOAT_WITHIN(1.02e6 * 5e-3, 1.02e6, a.bitRate);
}
void test_masks_count_traces_through_the_opening() {
    std::memset(bytes, 0, sizeof bytes);
    Signal clean;
    EyeHistory eye(bytes, sizeof bytes);
    EyeOptions o; o.mask = EyeMask::Medium;
    auto e = fold(eye, Record(synthesize(clean, 65536), nullptr, clean.fs), o, 2);
    TEST_ASSERT_TRUE(e.mask);
    TEST_ASSERT_EQUAL_FLOAT(0, e.maskHits);
    int16_t x[6], y[6];
    TEST_ASSERT_TRUE(eye.maskCorners(x, y));
    TEST_ASSERT_TRUE(x[0] < x[1] && x[1] < x[2] && x[2] < x[3] && y[1] < y[0] && y[4] > y[0]);
    uint16_t l, rgt;
    TEST_ASSERT_TRUE(eye.maskSpan(unsigned(y[0]), l, rgt));
    TEST_ASSERT_TRUE(rgt > l);
    std::memset(bytes, 0, sizeof bytes);
    Signal bad; bad.rate = 20e6; bad.rise = 30e-9; bad.rj = 3e-9; bad.noise = 8; bad.bits = 8000; // A closing eye.
    const Record r(synthesize(bad, 65536), nullptr, bad.fs);
    e = fold(eye, r, o, 2);
    TEST_ASSERT_TRUE(e.maskFailed());
    const unsigned count = eye.records();
    eye.changeMask(EyeMask::Small, r.axes[0]);
    TEST_ASSERT_EQUAL_FLOAT(0, eye.result().maskHits);
    TEST_ASSERT_FALSE(eye.result().maskTested);
    TEST_ASSERT_TRUE(eye.maskCorners(x, y));
    const int top = y[1], bottom = y[4];
    Axis inverted = r.axes[0];
    inverted.factor = -inverted.factor;
    eye.changeMask(EyeMask::Small, inverted);
    TEST_ASSERT_TRUE(eye.maskCorners(x, y));
    TEST_ASSERT_TRUE(y[1] > y[4] && top < bottom);
    TEST_ASSERT_TRUE(eye.maskSpan(unsigned(y[1]), l, rgt));
    TEST_ASSERT_EQUAL_INT(x[2] - x[1], rgt - l);
    eye.changeMask(EyeMask::Off, inverted);
    TEST_ASSERT_FALSE(eye.maskCorners(x, y));
    TEST_ASSERT_FALSE(eye.result().mask);
    TEST_ASSERT_EQUAL_UINT(count, eye.records());
}
void test_the_history_fades_and_the_counts_stay_in_range() {
    std::memset(bytes, 0, sizeof bytes);
    Signal s;
    const Record r(synthesize(s, 65536), nullptr, s.fs);
    EyeHistory eye(bytes, sizeof bytes);
    fold(eye, r, EyeOptions{}, 30); // Enough crossings to halve the plane at least once (the peak stays below the top).
    const auto p = eye.planes();
    unsigned peak = 0;
    for (unsigned yy = 0; yy < p.height; ++yy) for (unsigned xx = 0; xx < p.width; ++xx) peak = std::max<unsigned>(peak, p.level(xx, yy));
    TEST_ASSERT_TRUE(peak >= 12 && peak <= 15);
    const unsigned before = levelSum(eye), pixels = lit(eye);
    const double uis = eye.result().uis;
    TEST_ASSERT_FALSE(eye.age(30000, 0));    // Infinite: nothing fades.
    TEST_ASSERT_FALSE(eye.age(30500, 1));    // Half a half-life later.
    TEST_ASSERT_TRUE(eye.age(31600, 1));
    TEST_ASSERT_EQUAL_UINT(before - pixels, levelSum(eye)); // Every level one step down, none below 0.
    TEST_ASSERT_FLOAT_WITHIN(uis * 0.01, uis / 2, eye.result().uis);
    eye.clear();
    TEST_ASSERT_TRUE(eye.empty());
}
void test_extreme_thresholds_and_expired_timing() {
    std::vector<int16_t> data(8193);
    for (unsigned i = 0; i < data.size(); ++i) data[i] = (i / 16) & 1 ? 60 : -60;
    const Record r(data, nullptr, 16e6);
    EyeHistory eye(bytes, sizeof bytes);
    EyeOptions o;
    for (uint8_t threshold : {10, 90}) {
        eye.clear();
        o.threshold = threshold;
        const auto result = fold(eye, r, o);
        TEST_ASSERT_EQUAL(EyeStatus::Locked, result.status);
        TEST_ASSERT_TRUE(result.timing);
        TEST_ASSERT_FLOAT_WITHIN(200, 1e6, result.bitRate);
        TEST_ASSERT_TRUE(eye.age(2000, 1));
        const auto aged = eye.result();
        TEST_ASSERT_FALSE(aged.timing);
        TEST_ASSERT_TRUE(std::isfinite(aged.jitterPp) && std::isfinite(aged.widthUi));
    }
}
void test_uart_idle_before_the_fold_and_slow_start_bits() {
    for (unsigned period : {16U, 256U}) {
        const unsigned idle = 72000;
        std::vector<int16_t> data(idle + 96 * period, 60);
        for (unsigned i = idle; i < data.size(); ++i) {
            const unsigned n = (i - idle) / period % 16;
            if (n < 9 && !(n & 1)) data[i] = -60;
        }
        const Record r(data, nullptr, 1e6 * period);
        EyeOptions o;
        o.clock = EyeClock::Uart;
        o.bitRate = 1000000;
        EyeHistory eye(bytes, sizeof bytes);
        eye.clear();
        const auto result = fold(eye, r, o);
        TEST_ASSERT_EQUAL(EyeStatus::Locked, result.status);
        TEST_ASSERT_TRUE(result.baud && result.levels && result.timing);
        TEST_ASSERT_FLOAT_WITHIN(0.01, 0, result.baudErrorPercent);
        TEST_ASSERT_TRUE(lit(eye) > 200);
    }
}
void test_clock_pair_order_nyquist_and_packed_fade_tails() {
    std::vector<int16_t> clock(8195), data(clock.size());
    for (unsigned i = 0; i < clock.size(); ++i) {
        clock[i] = (i & 1) ? 64 : -64;
        data[i] = (i / 8) & 1 ? -50 : 50;
    }
    const Record r(clock, &data, 40e6);
    EyeOptions o;
    o.channel = 1;
    o.clock = EyeClock::Falling;
    o.window = 1;
    // An unaligned buffer, odd width and odd row count exercise both partial words.
    constexpr unsigned width = 297, height = 191;
    const size_t size = EyeHistory::bytesFor(width, EyeHistory::rows(height));
    std::vector<uint8_t> storage(size + 2, 0);
    storage.front() = storage.back() = 0xa5;
    EyeHistory eye(storage.data() + 1, size);
    TEST_ASSERT_EQUAL(EyeStatus::Waiting, eye.add(r.view(), o, r.axes, 1, height, scratch, 0));
    TEST_ASSERT_EQUAL(EyeStatus::Locked, eye.add(r.view(), o, r.axes, width, height, scratch, 0));
    TEST_ASSERT_FLOAT_WITHIN(1, 20e6, eye.result().bitRate);
    TEST_ASSERT_TRUE(eye.hasClockTrace());
    TEST_ASSERT_TRUE(lit(eye) > 0);
    const auto plane = eye.planes();
    const unsigned pixels = plane.width * plane.height;
    auto *levels = const_cast<uint8_t *>(plane.data);
    auto *clocks = const_cast<uint8_t *>(plane.clock);
    for (unsigned i = 0; i < (pixels + 1) / 2; ++i) levels[i] = uint8_t(i);
    for (unsigned i = 0; i < (pixels + 3) / 4; ++i) clocks[i] = uint8_t(i);
    unsigned elapsed = 0;
    for (unsigned steps : {1U, 2U, 16U}) {
        elapsed += steps;
        TEST_ASSERT_TRUE(eye.age(1000 * elapsed, 1));
        for (unsigned i = 0; i < (pixels + 1) / 2; ++i) {
            const auto decay = [elapsed](int n) { return std::max(0, n - int(elapsed)); };
            TEST_ASSERT_EQUAL_UINT8(decay(i & 15) | (decay((i >> 4) & 15) << 4), levels[i]);
        }
        for (unsigned i = 0; i < (pixels + 3) / 4; ++i) {
            unsigned expected = 0;
            for (unsigned j = 0; j < 8; j += 2)
                expected |= unsigned(std::max(0, int((i >> j) & 3) - int(elapsed))) << j;
            TEST_ASSERT_EQUAL_UINT8(expected, clocks[i]);
        }
    }
    TEST_ASSERT_EQUAL_UINT8(0xa5, storage.front());
    TEST_ASSERT_EQUAL_UINT8(0xa5, storage.back());
}
void test_window_and_clock_place_the_opening() {
    EyeOptions o;
    TEST_ASSERT_EQUAL_FLOAT(-0.5, EyeHistory::left(o));
    o.window = 1; TEST_ASSERT_EQUAL_FLOAT(0, EyeHistory::left(o));
    o.window = 3; TEST_ASSERT_EQUAL_FLOAT(-1, EyeHistory::left(o));
    o.clock = EyeClock::Both; o.window = 2; TEST_ASSERT_EQUAL_FLOAT(-1, EyeHistory::left(o));
    TEST_ASSERT_EQUAL_FLOAT(0, EyeHistory::centre(o));
    EyeOptions bad; bad.threshold = 95; TEST_ASSERT_FALSE(bad.valid());
    bad = {}; bad.window = 4; TEST_ASSERT_FALSE(bad.valid());
    bad = {}; bad.frameBits = 6; TEST_ASSERT_FALSE(bad.valid());
    TEST_ASSERT_TRUE(EyeOptions{}.valid());
}

void test_options_pack_into_three_bytes_and_keep_their_size() {
    TEST_ASSERT_EQUAL_UINT8(0, EyeOptions{}.packed().a);
    TEST_ASSERT_EQUAL_UINT8(0, EyeOptions{}.packed().b);
    TEST_ASSERT_EQUAL_UINT8(0, EyeOptions{}.packed().c);
    for (uint32_t rate : EyeOptions::Rates)
        for (unsigned clock = 0; clock < unsigned(EyeClock::Count); ++clock)
            for (uint8_t window = 1; window <= 3; ++window)
                for (uint8_t frame = EyeOptions::MinimumFrameBits; frame <= EyeOptions::MaximumFrameBits; ++frame) {
                    EyeOptions e; e.bitRate = rate; e.clock = EyeClock(clock); e.window = window; e.frameBits = frame;
                    e.channel = uint8_t(frame & 1); e.mask = EyeMask(window % 4); e.history = uint8_t(window % 3); e.threshold = uint8_t(10 * (frame - 6));
                    TEST_ASSERT_TRUE(e.valid());
                    Options o; o.eye(e);
                    TEST_ASSERT_TRUE(o.eye() == e);
                    TEST_ASSERT_TRUE(o.valid());
                }
    Options o; o.eyePacked2 = 0x0f; // Threshold index 15: no such threshold.
    TEST_ASSERT_FALSE(o.valid());
    TEST_ASSERT_EQUAL_UINT32(115200, EyeOptions::nearestRate(115000));
    TEST_ASSERT_EQUAL_UINT32(250000, EyeOptions::nearestRate(250000));
    TEST_ASSERT_EQUAL_UINT32(0, EyeOptions::nearestRate(0));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_the_bytes_fit_the_persistence_bitmap);
    RUN_TEST(test_zero_bytes_are_an_empty_eye);
    RUN_TEST(test_nrz_recovered_clock_measures_rate_levels_jitter_and_edges);
    RUN_TEST(test_a_bit_rate_set_is_used_and_a_wrong_one_refused);
    RUN_TEST(test_statuses_for_signals_it_cannot_fold);
    RUN_TEST(test_edges_faster_than_the_sampling_are_flagged);
    RUN_TEST(test_a_signal_gone_clears_the_eye);
    RUN_TEST(test_beyond_bandwidth_and_phase_gaps_are_flagged);
    RUN_TEST(test_clocked_bus_measures_setup_and_hold);
    RUN_TEST(test_uart_frames_and_the_line_rate_against_the_one_set);
    RUN_TEST(test_masks_count_traces_through_the_opening);
    RUN_TEST(test_the_history_fades_and_the_counts_stay_in_range);
    RUN_TEST(test_extreme_thresholds_and_expired_timing);
    RUN_TEST(test_uart_idle_before_the_fold_and_slow_start_bits);
    RUN_TEST(test_clock_pair_order_nyquist_and_packed_fade_tails);
    RUN_TEST(test_window_and_clock_place_the_opening);
    RUN_TEST(test_options_pack_into_three_bytes_and_keep_their_size);
    return UNITY_END();
}
