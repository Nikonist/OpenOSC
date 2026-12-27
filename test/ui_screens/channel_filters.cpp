// Channel > Filter through plot::Model alone, without a view.
#include "channel_filters.hpp"
#include "openosc/ui/scope/source.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace openosc;
namespace {
plot::Storage storage;
scope::SpectrumStorage spectrum;
} // namespace
// A filtered channel's CLIP mark follows its input's points in the window, also where the interpolation and the
// filter read beyond it: one clipped point inside, at each edge and around them, in sparse and aggregated views.
bool filteredClipWindow() {
    plot::Model model(storage, spectrum);
    model.reset();
    plot::ChannelFilters filters;
    filters.channels[0].kind(plot::FilterKind::LowPass);
    model.filters(filters);
    bool ok = true;
    for (const unsigned samples : {1001U, 8192U}) // 200 points across the plot, 1638.
        for (const auto method : {plot::Interpolation::Linear, plot::Interpolation::Spline, plot::Interpolation::Sinc})
            for (const auto style : {plot::Style::Vectors, plot::Style::Points})
                for (const bool lonely : {false, true}) { // MATH without its second input reads point by point.
                    std::vector<uint16_t> words(samples);
                    const uint16_t *banks[] = {words.data(), nullptr, nullptr, nullptr};
                    scope::FrameMetadata m;
                    m.samples = m.ring = samples;
                    m.samplesPerSecond = {1000000, 1};
                    m.layout = scope::Layout::Linear;
                    for (auto &channel : m.channels) { channel.enabled = channel.calibrated = true; channel.voltsPerCode = .04; channel.millivoltsPerDivision = 1000; }
                    m.channels[1].enabled = !lonely;
                    plot::Options o;
                    o.zoom = 5; o.interpolation = method; o.style = style;
                    if (lonely) o.math = plot::Math::Add;
                    model.configure(o);
                    static uint32_t sequence = 0;
                    const auto clipped = [&](int point) {
                        if (point >= 0) words[point] = 0x80; // CH1 at -128, CH2 at 0.
                        m.sequence = ++sequence;
                        const bool drawn = model.project(scope::FrameView(m, banks, samples), 300, 150, sequence * 20);
                        if (point >= 0) words[point] = 0;
                        ok &= drawn && model.filterState(0) == plot::FilterState::Applied;
                        return storage.traces[0].adcClipped;
                    };
                    ok &= !clipped(-1);
                    const int first = int(storage.screen.first), last = int(storage.screen.last);
                    ok &= first > 8 && last > first + 8 && last + 8 < int(samples) && storage.screen.aggregated == (samples > 1001);
                    for (int i = 0; i < 8; ++i) {
                        ok &= clipped(first + i) && clipped(last - 1 - i);
                        ok &= !clipped(first - 1 - i) && !clipped(last + i);
                    }
                    if (!ok) {
                        std::printf("Filtered CLIP FAILED: %u points, interpolation %d, style %d, MATH %d\n", samples, int(method), int(style), lonely);
                        return false;
                    }
                }
    return true;
}
// Whole columns are read and filtered in blocks: each is the reduction of its points filtered one by one, with MATH
// and an unfiltered channel as they are without a filter.
bool filteredColumns() {
    constexpr uint32_t Samples = 32768;
    constexpr double Tau = 6.283185307179586;
    using K = plot::FilterKind;
    using M = plot::Math;
    plot::Model model(storage, spectrum);
    model.reset();
    std::vector<uint16_t> linear(Samples), lanes[4];
    for (auto &lane : lanes) lane.resize(Samples / 4);
    scope::FrameMetadata m;
    m.samples = m.ring = Samples;
    m.origin = 20001; // The ring's end is inside a column.
    m.samplesPerSecond = {1000000, 1};
    m.channels[0].zeroCode = 4.5; m.channels[1].zeroCode = -9.25;
    for (auto &channel : m.channels) { channel.enabled = channel.calibrated = true; channel.voltsPerCode = .04; channel.millivoltsPerDivision = 1000; }
    m.channels[1].voltsPerCode = .02;
    for (uint32_t i = 0; i < Samples; ++i) {
        const auto one = int8_t(std::lround(60 * std::sin(Tau * 200 * i / 1e6) + 40 * std::sin(Tau * 90000 * i / 1e6)));
        const auto two = int8_t(std::lround(50 * std::cos(Tau * 150 * i / 1e6) + 30 * std::sin(Tau * 47000 * i / 1e6)));
        const uint32_t p = (m.origin + i) % Samples;
        linear[p] = lanes[p & 3][p >> 2] = uint16_t(uint8_t(one) | uint8_t(two) << 8);
    }
    const uint16_t *flat[] = {linear.data(), nullptr, nullptr, nullptr};
    const uint16_t *banks[] = {lanes[0].data(), lanes[1].data(), lanes[2].data(), lanes[3].data()};
    const auto project = [&](const plot::ChannelFilters &filters) {
        model.filters(filters);
        ++m.sequence;
        const bool four = m.layout == scope::Layout::FourBanks;
        return model.project(scope::FrameView(m, four ? banks : flat, four ? Samples / 4 : Samples), 300, 150, m.sequence * 20);
    };
    const auto same = [&](unsigned trace, const plot::Trace &raw) {
        return !std::memcmp(raw.columns, storage.traces[trace].columns, 300 * sizeof raw.columns[0]);
    };
    for (const auto layout : {scope::Layout::Linear, scope::Layout::FourBanks})
        for (const auto &[one, two] : {std::pair(K::LowPass, K::HighPass), std::pair(K::Off, K::LowPass), std::pair(K::Notch50, K::Off), std::pair(K::HighPass, K::Notch60)})
            for (const auto math : {M::Off, M::Subtract, M::Multiply, M::LowPass})
                for (const unsigned zoom : {1U, 3U})
                    for (const auto grade : {plot::Grade::Off, plot::Grade::Phosphor}) {
                        m.layout = layout;
                        m.samplesPerSecond = {one >= K::Notch50 || two >= K::Notch50 ? 200000U : 1000000U, 1};
                        plot::Options o;
                        o.math = math; o.zoom = uint8_t(zoom);
                        o.channels[0].grade = grade;
                        model.configure(o);
                        plot::ChannelFilters filters;
                        bool ok = project(filters);
                        const plot::Trace raw[] = {storage.traces[0], storage.traces[1], storage.traces[2]};
                        filters.channels[0].kind(one); filters.channels[1].kind(two);
                        for (auto &f : filters.channels) f.cutoffHz(3000);
                        ok &= project(filters) && storage.screen.aggregated && same(2, raw[2]);
                        // The same points one at a time.
                        const bool four = layout == scope::Layout::FourBanks;
                        const scope::FrameView frame(m, four ? banks : flat, four ? Samples / 4 : Samples);
                        plot::Statistics statistics;
                        plot::Source source(frame, o, statistics, &filters);
                        const auto &view = model.viewport();
                        const auto clip = [&](int64_t point) { return uint32_t(std::clamp<int64_t>(point, 0, Samples)); };
                        source.prepareFilters(clip(plot::Viewport::floorSample(view.startQ16)),
                                              clip(plot::Viewport::floorSample(view.startQ16 + int64_t(view.spanQ16)) + 1));
                        for (unsigned c = 0; c < 2; ++c) {
                            const bool on = filters.channels[c].on();
                            ok &= source.filtered(c) == on && model.filterState(c) == (on ? plot::FilterState::Applied : plot::FilterState::Off);
                            if (!on) { ok &= same(c, raw[c]); continue; }
                            plot::Viewport::Columns columns(view, 0, Samples);
                            uint32_t at = columns.boundary();
                            for (unsigned x = 0; x < 300 && ok; ++x) {
                                columns.next();
                                std::vector<int32_t> values;
                                for (; at < columns.boundary(); ++at) values.push_back(source.filteredQ8(at, c));
                                const auto low = std::min_element(values.begin(), values.end()), high = std::max_element(values.begin(), values.end());
                                const auto &axis = model.axis(c);
                                const auto pixel = [&](int32_t value) { return axis.pixel(value, 4096); };
                                const auto &column = storage.traces[c].columns[x];
                                ok &= column.first == pixel(values.front()) && column.last == pixel(values.back()) &&
                                      column.a == pixel(std::min(low, high) == low ? *low : *high) && column.b == pixel(std::min(low, high) == low ? *high : *low);
                            }
                        }
                        if (!ok) {
                            std::printf("Filtered columns FAILED: layout %d, filters %d %d, MATH %d, zoom %u, grade %d\n", int(layout), int(one), int(two), int(math), zoom, int(grade));
                            return false;
                        }
                    }
    return true;
}
