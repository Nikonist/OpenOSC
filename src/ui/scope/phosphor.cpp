#include "phosphor.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>
#if defined(__ARM_FEATURE_DSP)
#include <arm_acle.h>
#endif

namespace openosc::plot {
namespace {
// The faintest visible vector joins samples. A square-root response preserves
// low counts while distinguishing the dwell at the crests of a sine wave.
constexpr uint8_t Intensity[] = {
    2, 3, 4, 5, 5, 6, 6, 6, 7, 7, 7, 7, 8, 8, 8, 8,
    9, 9, 9, 9, 9, 9, 10, 10, 10, 10, 10, 10, 11, 11, 11, 11,
    11, 11, 11, 12, 12, 12, 12, 12, 12, 12, 13, 13, 13, 13, 13, 13,
    13, 13, 13, 14, 14, 14, 14, 14, 14, 14, 14, 14, 15, 15, 15, 15, 15
};
// A short beam profile for dense vectors. Spread dwell time by one pixel
// before applying the intensity curve. Never draw beyond the measured span.
uint32_t spread(uint32_t *rows, int top, int bottom) {
    uint32_t peak = 0, previous = 0;
    for (int y = top; y <= bottom; ++y) {
        const auto current = rows[y];
        rows[y] = previous + 2 * current + (y < bottom ? rows[y + 1] : 0);
        peak = std::max(peak, rows[y]);
        previous = current;
    }
    return peak;
}
// For a broad sweep with few samples per column, normalising individual hits
// to white exposes the sample clock. Each straight segment takes one sample
// interval: give each crossed row 1/distance, half that at either end. Two
// range updates and a prefix sum avoid a loop over every pixel of every edge.
uint32_t dwell(scope::SpectrumStorage::Distributions &work, unsigned c, unsigned n,
               int previous, int top, int bottom, uint32_t &peak) {
    constexpr int Unit = 2048;
    const unsigned height = bottom - top + 1;
    auto *delta = work.delta;
    auto *rows = work.rows;
    std::fill(delta + top, delta + bottom + 2, 0);
    unsigned motion = 0;
    for (unsigned i = 0; i < n; ++i) {
        const int y = int(work.row[c][work.codes[c][i]]) - 1;
        if (previous >= top && previous <= bottom) {
            const int lo = std::min(previous, y), hi = std::max(previous, y);
            if (hi == lo) {
                delta[lo] += Unit;
                delta[lo + 1] -= Unit;
            } else {
                // Flat rails and full-height steps have no intermediate level.
                // Measure partial transitions instead of requiring a fixed
                // number of occupied rows in every column.
                motion += std::min(hi - lo, bottom - top - (hi - lo));
                const int half = (Unit / 2 + (hi - lo) / 2) / (hi - lo);
                delta[lo] += half;
                delta[lo + 1] += half;
                delta[hi] -= half;
                delta[hi + 1] -= half;
            }
        }
        previous = y;
    }
    if (motion * 10 < n * (height - 1)) return 0;
    // Retain some weight at actual hits. Use the mean time per visible row as
    // exposure so a single slow segment cannot dim a whole column. Broaden
    // the beam once more for very sparse traces, always inside the extrema.
    const unsigned mean = Unit * n / height;
    int time = 0;
    for (int y = top; y <= bottom; ++y) {
        time += delta[y];
        rows[y] = time + rows[y] * (mean / 2);
    }
    peak = spread(rows, top, bottom);
    if (height <= 4 * n) return 12 * mean;
    peak = spread(rows, top, bottom);
    return 48 * mean;
}
// Two weighted positions and two squared positions per pair on Cortex-M7.
// With d <= 181 both coefficients fit signed halfwords. Even if every row
// has 1024 hits, the second moment is <= 1024 * sum(0..181 squared) < 2^31.
struct Moments {
    float mass = 0, sum = 0, squares = 0;
};
Moments moments(const uint32_t *rows, int lo, int hi, uint32_t peak) {
    if (hi <= 181 && peak <= 1024) {
        uint32_t mass = 0, sum = 0, squares = 0;
        int d = lo;
#if defined(__ARM_FEATURE_DSP)
        for (; d < hi; d += 2) {
            const uint32_t pair = rows[d] | (rows[d + 1] << 16);
            const uint32_t next = d + 1;
            mass += rows[d] + rows[d + 1];
            sum = __smlad(pair, d | (next << 16), sum);
            squares = __smlad(pair, d * d | ((next * next) << 16), squares);
        }
#endif
        for (; d <= hi; ++d) {
            mass += rows[d];
            sum += rows[d] * d;
            squares += rows[d] * d * d;
        }
        return {float(mass), float(sum), float(squares)};
    }
    Moments result;
    for (int d = lo; d <= hi; ++d) {
        const float weight = float(rows[d]);
        result.mass += weight;
        result.sum += weight * d;
        result.squares += weight * d * d;
    }
    return result;
}

// Soft emphasises the centre of the distribution. Estimate the spread again
// without distant outliers, keeping their actual extent visible at low intensity.
bool soft(const uint32_t *rows, int top, int bottom, uint32_t peak, uint32_t *strip, unsigned shift, int bridge) {
    int lo = top, hi = bottom;
    float centre = 0, variance = 0;
    for (unsigned pass = 0; pass < 2; ++pass) {
        const auto [mass, sum, squares] = moments(rows + top, lo - top, hi - top, peak);
        if (!mass) break;
        const float scale = 1.f / mass;
        centre = sum * scale;
        variance = std::max(1.f, squares * scale - centre * centre);
        if (pass) break;
        // A bell between two pulse levels makes the rare transition samples
        // brighter than either rail. Use actual dwell for a hollow centre.
        const int quarter = (bottom - top) / 4;
        if (quarter >= 2) {
            uint32_t middle = 0;
            for (int y = top + quarter; y <= bottom - quarter; ++y) middle += rows[y];
            if (float(middle) * 8 < mass) {
                // Ignore isolated outliers even with very long records.
                const auto limit = std::max<uint32_t>(1, uint32_t(mass) >> 8);
                uint32_t upper = 0, lower = 0;
                for (int i = 0; i < quarter; ++i) {
                    upper += rows[top + i];
                    lower += rows[bottom - i];
                }
                if (upper > limit && lower > limit) return false;
            }
        }
        const float radius = 3.f * std::sqrt(variance);
        lo = std::max(top, top + int(centre - radius + .5f));
        hi = std::min(bottom, top + int(centre + radius + .5f));
        if (lo == top && hi == bottom) break;
    }
    // 1 + round(14 * exp(-i / 8)). Empty portions of a pulse stay faint.
    static constexpr uint8_t bell[] = {15,13,12,11,9,8,8,7,6,6,5,5,4,4,3,3,3,3,2,2,2,2,2,2,2,2,2};
    const float scale = 6.25f / variance;
    int next = top;
    for (int y = top; y <= bottom; ++y) {
        if (!rows[y] && y >= next) {
            if (!bridge) continue;
            // Connect adjacent ADC codes even when magnified. Longer gaps
            // stay faint. Interpolated pixels never contribute to moments.
            next = y + 1;
            while (next <= bottom && !rows[next]) ++next;
            if (y == top || next > bottom || next - y > bridge) {
                for (; y < next; ++y) strip[y] |= 1U << shift;
                --y;
                continue;
            }
        }
        const float d = float(y - top) - centre;
        const unsigned i = unsigned(d * d * scale);
        strip[y] |= uint32_t(i < sizeof bell ? bell[i] : 1) << shift;
    }
    return true;
}
} // namespace

unsigned Model::phosphorMask() const {
    const auto &p = storage_.persistence;
    if (!viewport_.aggregates() || options_.averaging > 1 || options_.reduction == Reduction::Mean) return 0;
    unsigned mask = 0;
    for (unsigned c = 0; c < 2; ++c) {
        const auto &channel = options_.channels[c];
        // A filtered channel draws its trace (Channel > Filter): Phosphor counts the record's codes.
        if (p.phosphor(c) && channel.visible && metadata_.channels[c].enabled && !filters_.channels[c].on() &&
            (channel.fixedPhosphor() || p.hasPixels(c) || dirty_ || held_))
            mask |= 1U << c;
    }
    return mask;
}

Phosphor::Phosphor(Persistence &plane, scope::SpectrumStorage &scratch, const Options &options,
                   const Viewport &view, const Axis *axes, unsigned mask, bool fresh, bool stream, uint32_t now)
    : plane_(plane), work_(*new (&scratch.distributions) scope::SpectrumStorage::Distributions),
      options_(options), view_(view), active_(mask) {
    static_assert(MaximumHeight + 1 <= UINT8_MAX);
    // Use the same reducer for neighbouring columns of unequal sizes. Only
    // short vector windows need chronological codes and temporal integration.
    ordered_ = options.style == Style::Vectors &&
               view.spanQ16 + 65536 <= (uint64_t(view.width) * sizeof work_.codes[0] << 16);
    for (unsigned c = 0; c < 2; ++c) {
        if (!plane_.phosphor(c)) continue;
        if (plane_.hasPixels(c)) lit_ |= 1U << c;
        if (!fresh && plane_.hasPixels(c)) {
            keep_ |= 1U << c;
            active_ &= ~(1U << c);
            continue;
        }
        blend_[c] = plane_.beginPhosphor(c, stream && ordered_, now);
        std::memset(work_.strip[c], 0, view.height * sizeof(uint32_t));
        const auto &axis = axes[c];
        // At most one pixel per code. The Q32 factor then fits in 26 signed bits.
        if (options.style == Style::Vectors && options.channels[c].grade != Grade::PhosphorSoft &&
            std::abs(axis.factor) <= (1 << 24))
            fractional_ |= 1U << c;
        for (int code = -128; code < 128; ++code) {
            work_.row[c][uint8_t(code)] = uint8_t(1 + std::clamp<int>(axis.pixel(code * 256), -1, view.height));
            if (fractional_ & (1U << c)) {
                const int64_t y = int64_t(axis.origin) * (1LL << 32) - (code * 256 - axis.zeroQ8) * axis.factor;
                work_.rowQ4[c][uint8_t(code)] = uint16_t(std::clamp<int64_t>((y + (1 << 27)) >> 28, 0, view.height * 16));
            }
        }
    }
}

// Several adjacent broad columns distinguish a dense sweep from an isolated
// edge. Hysteresis is per channel and changes only on a projection.
bool Phosphor::dense(unsigned c, const ScreenSeries &screen) const {
    const unsigned count = screen.count[c];
    if (!count) return false;
    const auto *row = work_.row[c];
    const int swing = std::abs(int(row[uint8_t(screen.maximum[c])]) - row[uint8_t(screen.minimum[c])]);
    if (swing < 8) return false;
    const unsigned threshold = std::max(1, (screen.maximum[c] - screen.minimum[c]) * 2 / 5);
    unsigned run = 0, filled = 0;
    for (unsigned x = 0; x < count; ++x) {
        run = screen.spans[c][x] >= threshold ? run + 1 : 0;
        if (run >= 4) filled += run == 4 ? 4 : 1;
    }
    return filled * ((lit_ & (1U << c)) ? 20U : 10U) >= count;
}
bool Phosphor::finish(const scope::FrameView &frame, const ScreenSeries &screen,
                      const Trace *traces, Statistics &statistics) {
    for (unsigned c = 0; c < 2; ++c) {
        if (!plane_.phosphor(c) || (keep_ & (1U << c))) continue;
        constexpr auto group = Persistence::FinitePixelsPerWord;
        const auto end = (view_.width + group - 1) / group;
        if (active(c)) flush(c, end);
        if (options_.channels[c].grade != Grade::PhosphorAuto || !traces[c].enabled) continue;
        if (traces[c].mean || !dense(c, screen)) {
            plane_.clearPhosphor(c);
            continue;
        }
        if (active(c)) continue;
        // A sparse Auto channel took the ordinary path (including the column
        // cache). On the first dense record alone, grade it now, so a transient
        // or a single shot does not have to wait for another acquisition.
        Viewport::Columns columns(view_, 0, frame.metadata().samples);
        uint32_t first = columns.boundary();
        for (unsigned x = 0; x < view_.width; ++x) {
            columns.next();
            const uint32_t last = columns.boundary();
            auto reader = frame.cursor(scope::Channel(c), first);
            scope::ColumnStats stats;
            if (!column(reader, c, x, last - first, stats)) return false;
            statistics.sourceReads += last - first;
            first = last;
        }
        flush(c, end);
    }
    return true;
}

void Phosphor::beginPair() {
    std::memset(work_.counts, 0, sizeof work_.counts);
}
// Reduce every corrected sample once. The packed reducer also supplies all
// ordinary column statistics used by screen readouts, references and peaks.
[[gnu::noinline]] bool Phosphor::column(scope::FrameView::Cursor &reader, unsigned c, unsigned x,
                                       uint32_t n, scope::ColumnStats &stats) {
    if (!n) { previous_[c] = Missing; return true; }
    auto &histogram = work_.counts[c];
    if (ordered(n)) {
        std::memset(histogram.hits, 0, sizeof histogram.hits);
        stats = {};
        auto *codes = work_.codes[c];
        if (reader.run(n, [&](int16_t code) {
                codes[stats.count] = uint8_t(code);
                ++histogram.hits[uint8_t(code)];
                stats.add(code);
            }) != n) return false;
    } else if (reader.column(n, stats, histogram) != n) return false;
    shade(c, x, stats.low, stats.high, stats.last, stats.count);
    return true;
}

[[gnu::noinline]] void Phosphor::shade(unsigned c, unsigned x, int low, int high, int last, uint32_t n) {
    if (!n) { previous_[c] = Missing; return; }
    const auto &histogram = work_.counts[c];
    const auto *map = work_.row[c];
    const int a = int(map[uint8_t(low)]) - 1, b = int(map[uint8_t(high)]) - 1;
    int top = std::min(a, b), bottom = std::max(a, b);
    const int previousRow = previous_[c];
    if (options_.style == Style::Vectors && previousRow != Missing) {
        top = std::min(top, previousRow);
        bottom = std::max(bottom, previousRow);
    }
    previous_[c] = int(map[uint8_t(last)]) - 1;
    top = std::max(top, 0);
    bottom = std::min(bottom, int(view_.height) - 1);
    if (top > bottom) return;

    // Combine eight columns in DTCM before touching each packed AXI word once.
    constexpr unsigned group = Persistence::FinitePixelsPerWord;
    auto &span = strip_[c];
    if (span.word != x / group) flush(c, x / group);
    span.top = std::min(span.top, unsigned(top));
    span.bottom = std::max(span.bottom, unsigned(bottom));
    const unsigned shift = (x % group) * 4;
    auto *strip = work_.strip[c];
    const unsigned height = unsigned(bottom - top + 1);
    if (height == 1 && a == b && a == top) {
        strip[top] |= Persistence::TopLevel << shift;
        return;
    }
    const bool beam = options_.style == Style::Vectors && n >= height && height >= 4;
    const bool centre = options_.channels[c].grade == Grade::PhosphorSoft;
    const bool points = options_.style == Style::Points;
    auto *rows = work_.rows;
    std::memset(rows + top, 0, (height + 1) * sizeof *rows);
    uint32_t peak = 0, exposure = 0;
    if (beam && !centre && (fractional_ & (1U << c)) && a >= 0 && b >= 0 && a < view_.height && b < view_.height) {
        // Split the dwell between adjacent rows, stopping at the measured
        // extrema. The final zero share can land on the scratch guard row.
        const auto *position = work_.rowQ4[c];
        const int lo = std::min(a, b) * 16, hi = std::max(a, b) * 16;
        for (int code = low; code <= high; ++code) {
            const uint32_t count = histogram.hits[uint8_t(code)];
            const int pos = std::clamp<int>(position[uint8_t(code)], lo, hi);
            const uint32_t share = count * (pos & 15);
            rows[pos >> 4] += 16 * count - share;
            rows[(pos >> 4) + 1] += share;
        }
    } else {
        // Merge codes at the same row. Track the longest gap between
        // consecutive codes at high vertical zoom.
        int edge = top, gap = 0;
        for (int i = 0; i <= high - low; ++i) {
            const uint8_t byte = uint8_t(a <= b ? low + i : high - i);
            const int y = int(map[byte]) - 1;
            if (y < 0 || y > bottom) continue;
            const uint32_t count = histogram.hits[byte];
            if (i) gap = std::max(gap, y - edge);
            edge = y + 1;
            rows[y] += count;
            peak = std::max(peak, rows[y]);
        }
        if (height > n && height >= 8 && ordered(n) && a >= 0 && b >= 0 &&
            a < view_.height && b < view_.height)
            exposure = dwell(work_, c, n, previousRow, top, bottom, peak);
        if (centre && soft(rows, top, bottom, peak, strip, shift, points ? 0 : std::max(1, gap))) return;
        // Expand adjacent populated codes only after Soft has inspected the
        // real counts. Do not extend a rail into a gap or past an endpoint.
        if (!exposure && !points && gap) {
            int previous = top;
            for (int y = top + 1; y <= bottom; ++y) {
                if (!rows[y]) continue;
                if (y > previous + 1 && y - previous - 1 <= gap && rows[previous])
                    std::fill(rows + previous + 1, rows + y, std::min(rows[previous], rows[y]));
                previous = y;
            }
        }
    }
    if (beam) peak = spread(rows, top, bottom);
    if (exposure) peak = exposure;
    // A 512K record times 16 substeps and the beam still fits in 32 bits.
    const uint32_t scale = (64U << 24) / std::max<uint32_t>(peak, 1);
    for (int y = top; y <= bottom; ++y) {
        if (points && !rows[y]) continue;
        const uint32_t level = centre && !rows[y] ? 1 : Intensity[(std::min(rows[y], peak) * scale + (1U << 23)) >> 24];
        strip[y] |= level << shift;
    }
}

void Phosphor::flush(unsigned c, unsigned end) {
    auto &span = strip_[c];
    const unsigned blend = blend_[c];
    // Visit even fully clipped or empty strips when fading an earlier trace.
    while (span.word < end) {
        if (blend || span.top <= span.bottom)
            plane_.writePhosphor(c, span.word, span.top, span.bottom, work_.strip[c], blend);
        ++span.word;
        span.top = MaximumHeight;
        span.bottom = 0;
    }
}

unsigned Persistence::beginPhosphor(unsigned c, bool stream, uint32_t now) {
    if (!phosphor(c)) return 0;
    const auto bit = uint8_t(1U << c);
    // A single shot, a gap in acquisition or an unaligned trace starts cold.
    const uint32_t dt = now - densityAt_[c];
    const unsigned blend = stream && (densityClock_ & bit) && hasPixels(c) && dt < 150 ? (dt < 40 ? 2 : 1) : 0;
    if (blend) {
        // Every word is visited once. Rebuild the row mask as the strips arrive.
        for (unsigned y = 0; y < height_; ++y) activeRows_[y] &= uint8_t(~bit);
        activeChannels_ &= uint8_t(~bit);
        peak_[c] = 0;
    } else clearPhosphor(c);
    if (stream) {
        densityClock_ |= bit;
        densityAt_[c] = now;
    }
    return blend;
}

namespace {
// Exponentially average the projected histogram in the existing 4-bit plane.
// Step a quarter or half towards the new level, rounding towards it so faint
// trails always reach zero and a steady waveform converges exactly.
template <unsigned Shift> uint32_t integrate(uint32_t old, uint32_t next) {
    constexpr uint32_t mask = 0x0f0f0f0fU;
    const auto lanes = [](uint32_t a, uint32_t b) {
        constexpr unsigned round = (1U << Shift) - 1;
#if defined(__ARM_FEATURE_DSP)
        const uint32_t up = __uqsub8(b, a);
        const uint32_t down = __uqsub8(a, b);
        return a + (((up + round * 0x01010101U) >> Shift) & mask) - (((down + round * 0x01010101U) >> Shift) & mask);
#else
        // The guard bit is set in each byte where b >= a. Round up there.
        const uint32_t rise = (((b | 0x80808080U) - a) >> 7) & 0x01010101U;
        return ((round * a + b + round * rise) >> Shift) & mask;
#endif
    };
    return lanes(old & mask, next & mask) | (lanes((old >> 4) & mask, (next >> 4) & mask) << 4);
}
} // namespace

void Persistence::writePhosphor(unsigned c, unsigned word, unsigned top, unsigned bottom, uint32_t *strip, unsigned blend) {
    if (!phosphor(c) || word >= FiniteStride || !height_ || (!blend && bottom >= height_)) return;
    const uint8_t bit = uint8_t(1U << c);
    auto *plane = words_ + rowOffset(c, 0) + word;
    if (blend) {
        top = 0;
        bottom = height_ - 1;
    }
    uint32_t any = 0;
    for (unsigned y = top; y <= bottom; ++y) {
        auto &pixel = plane[y * FiniteStride];
        const uint32_t current = strip[y];
        strip[y] = 0;
        const auto old = blend ? pixel : 0;
        auto value = current;
        if (blend && old != current)
            value = blend == 2 ? integrate<2>(old, current) : integrate<1>(old, current);
        if (old != value) pixel = value;
        if (value) {
            activeRows_[y] |= bit;
            any |= value;
        }
    }
    if (any) {
        activeChannels_ |= bit;
        peak_[c] = TopLevel;
    }
}

bool Model::projectPhosphor(const scope::FrameView &frame, bool fresh, uint32_t now, const ColumnCache *cache) {
    auto &plane = storage_.persistence;
    // Resolved points, explicit HD mean and frame averaging keep their normal
    // trace, including the two-channel reducer and any cached columns.
    if (!viewport_.aggregates() || options_.averaging > 1 || options_.reduction == Reduction::Mean) {
        for (unsigned c = 0; c < 2; ++c) plane.clearPhosphor(c);
        return projectTime(frame, fresh, now, cache);
    }
    const unsigned mask = phosphorMask();
    const bool stream = fresh && !held_ && metadata_.triggered && !metadata_.rolling &&
                        options_.lockTrigger;
    Phosphor light(plane, spectrum_, options_, viewport_, axes_, mask, fresh, stream, now);
    if (!projectTime(frame, fresh, now, cache, light.active() ? &light : nullptr)) return false;
    return light.finish(frame, storage_.screen, storage_.traces, statistics_);
}
} // namespace openosc::plot
