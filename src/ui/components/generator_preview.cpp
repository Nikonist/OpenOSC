#include "openosc/ui/components/generator_preview.hpp"
#include "openosc/ui/text_direction.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/generator/capabilities.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace openosc::ui {
namespace {
// A DAC code on the preview's 0..1000 grid (the full 0..MaximumCode span of either board).
uint16_t grid(uint16_t code) {
    const uint32_t maximum = generator::ArbitraryLimits::MaximumCode;
    return uint16_t((code < maximum ? code : maximum) * 1000U / maximum);
}
// What of a program the picture shows (its pass time is not drawn).
bool samePicture(const generator::Program &a, const generator::Program &b) {
    return a.mode == b.mode && a.direction == b.direction && a.low == b.low && a.high == b.high &&
           a.cycles == b.cycles && a.idle == b.idle;
}
} // namespace
lv_obj_t *GeneratorPreview::create(lv_obj_t *parent) {
    valid_ = false;
    object_ = lv_obj_create(parent);
    lv_obj_remove_style_all(object_);
    lv_obj_set_scrollable(object_, false);
    // Keep both preview buffers off the main stack. Each LVGL object owns its
    // buffer across repaints and releases it even when a new theme replaces it.
    samples_ = static_cast<uint16_t *>(lv_malloc(2 * Columns * sizeof(uint16_t)));
    if (samples_) {
        lv_obj_add_event_cb(object_, [](lv_event_t *event) {
            lv_free(lv_event_get_user_data(event));
        }, LV_EVENT_DELETE, samples_);
        lv_obj_add_event_cb(object_, draw, LV_EVENT_DRAW_MAIN, this);
    }
    return object_;
}
// The samples as the generator holds each one: column c covers samples c*points/Columns ..
// ((c+1)*points-1)/Columns, so a short table draws its steps and a long one its every extreme (the
// first and the later in time, so the line runs through them in order). `codes`: DAC codes, else
// values already on the grid. A column's values are read before its pair is written.
void GeneratorPreview::reduce(const uint16_t *source, unsigned points, bool codes) {
    for (unsigned c = Columns; c-- > 0;) {
        const unsigned first = c * points / Columns, last = ((c + 1) * points - 1) / Columns;
        unsigned lowAt = first, highAt = first;
        for (unsigned k = first + 1; k <= last && k < points; ++k) {
            if (source[k] < source[lowAt]) lowAt = k;
            if (source[k] > source[highAt]) highAt = k;
        }
        const bool lowFirst = lowAt <= highAt;
        const uint16_t a = source[lowFirst ? lowAt : highAt], b = source[lowFirst ? highAt : lowAt];
        samples_[2 * c] = codes ? grid(a) : a;
        samples_[2 * c + 1] = codes ? grid(b) : b;
    }
}
// An Arbitrary waveform's periods on the plot, from its columns in time order and round the cycle (its
// end runs into its start: the table's edge counts too). Its detail: the peaks that rise above the
// valleys around them, and the edges (a step between neighbouring values), each by more than 8 % of its
// span. A sine, a pulse, a spike or a few steps: three periods; some more: two; more still: one, the
// whole width for its detail.
unsigned GeneratorPreview::arbitraryPeriods() const {
    constexpr unsigned N = 2 * Columns;
    const auto range = std::minmax_element(samples_, samples_ + N);
    const int span = *range.second - *range.first, hysteresis = std::max(8, span * 8 / 100);
    if (span <= hysteresis) return 3; // Level: nothing to lose.
    unsigned peaks = 0, edges = 0;
    int direction = 0, extreme = samples_[0], lowest = samples_[0], highest = samples_[0];
    for (unsigned i = 1; i < 2 * N; ++i) { // Twice round: the peaks of the second round count.
        const int value = samples_[i % N];
        if (i <= N && std::abs(value - int(samples_[i - 1])) > hysteresis) ++edges;
        if (!direction) {
            lowest = std::min(lowest, value); highest = std::max(highest, value);
            if (value - lowest > hysteresis) { direction = 1; extreme = value; }
            else if (highest - value > hysteresis) { direction = -1; extreme = value; }
        } else if (direction > 0) {
            if (value > extreme) extreme = value;
            else if (extreme - value > hysteresis) { peaks += i >= N; direction = -1; extreme = value; }
        } else {
            if (value < extreme) extreme = value;
            else if (value - extreme > hysteresis) { direction = 1; extreme = value; }
        }
    }
    const unsigned detail = std::max(peaks, (edges + 1) / 2);
    return detail <= 2 ? 3 : detail <= 6 ? 2 : 1;
}
// A sweep's picture, not its timing: about 1.5 cycles across the plot at its low end, up to 8 times
// as many at its high end (its own ratio when smaller), linear or exponential along the plot as the
// sweep is, rising to the right (Up), falling (Down) or both (Up-down). Into samples_[0..Columns).
void GeneratorPreview::chirp(const uint16_t *cycle, const generator::Program &program) {
    using P = generator::Program;
    const double ratio = std::min(8.0, double(P::Hertz[program.high]) / P::Hertz[program.low]);
    constexpr double slow = 1.5; // Cycle entries a column at the low end: 1.5 cycles a plot.
    double phase = 0;
    for (unsigned c = 0; c < Columns; ++c) {
        const double along = double(c) / (Columns - 1);
        const double x = program.direction == P::Direction::Up ? along : program.direction == P::Direction::Down ? 1 - along
                         : 1 - std::fabs(2 * along - 1);
        const double step = slow * (program.mode == P::Mode::Log ? std::pow(ratio, x) : 1 + (ratio - 1) * x);
        samples_[c] = cycle[unsigned(phase) % Columns];
        phase += step;
    }
}
// A built shape on the grid, spanning low_..high_; its burst group or its sweep's chirp.
void GeneratorPreview::build(const generator::Settings &settings) {
    auto preview = settings;
    preview.level = generator::Level::Custom;
    preview.minimumCode = 0;
    preview.maximumCode = 1000;
    const auto scale = [&](uint16_t *values, unsigned count) {
        for (unsigned i = 0; i < count; ++i) values[i] = uint16_t(low_ + uint32_t(values[i]) * (high_ - low_) / 1000);
    };
    const auto &program = settings.program;
    if (program.bursting()) { // The whole group in the buffer, a whole number of samples each period.
        const unsigned periods = program.periods(), count = 2 * Columns / periods * periods;
        valid_ = generator::WaveTable::build(preview, samples_, count);
        if (valid_) { scale(samples_, count); reduce(samples_, count, false); }
        return;
    }
    preview.continuous();
    uint16_t *cycle = samples_ + Columns; // One cycle in the upper half.
    valid_ = generator::WaveTable::build(preview, cycle, Columns);
    if (!valid_) return;
    scale(cycle, Columns);
    if (program.sweeping()) { // The chirp into the lower half, then each value to its column's pair from the last.
        chirp(cycle, program);
        for (unsigned c = Columns; c-- > 0;) samples_[2 * c] = samples_[2 * c + 1] = samples_[c];
        return;
    }
    // Spread from the upper half from the first: entry Columns + c is read before 2c and 2c + 1 are
    // written, and those never reach an entry still to read.
    for (unsigned c = 0; c < Columns; ++c) {
        const uint16_t value = cycle[c];
        samples_[2 * c] = samples_[2 * c + 1] = value;
    }
}
void GeneratorPreview::update(const generator::Settings &settings, uint32_t color, const uint16_t *samples, unsigned points, uint32_t revision) {
    if (!samples_) return;
    char level[sizeof level_];
    generator::LevelText::describe(settings, level, sizeof level, samples, points);
    const uint32_t shown = settings.arbitrary() && samples ? revision + 1 : 0; // Which waveform it draws (0: a built one).
    // A built shape on the ZT703S spans its level's DAC codes, so a small level draws small, as it plays
    // (the codes also follow the frequency: the sine's from 1 kHz). A PWM square is a logic level, the
    // ZT706S module has no codes, and Arbitrary draws its own: the whole height.
    uint16_t low = 0, high = 1000;
    if (generator::Capabilities::Levels && !settings.arbitrary() && !generator::Levels::pwm(settings)) {
        const auto codes = generator::Levels::codes(settings);
        low = grid(codes.minimum); high = grid(codes.maximum);
    }
    if (valid_ && shape_ == settings.shape && duty_ == settings.dutyPermille && color_ == color && revision_ == shown &&
        low_ == low && high_ == high && samePicture(program_, settings.program) && !std::strcmp(level, level_))
        return;
    std::memcpy(level_, level, sizeof level_);
    revision_ = shown;
    low_ = low; high_ = high;
    program_ = settings.program;
    if (settings.arbitrary()) {
        valid_ = samples && generator::ArbitraryLimits::points(points);
        if (valid_) reduce(samples, points, true);
        periods_ = uint8_t(valid_ ? arbitraryPeriods() : 1);
    } else {
        build(settings);
        periods_ = uint8_t(settings.program.active() ? 1 : 3); // A burst group or a chirp is drawn once.
    }
    shape_ = settings.shape;
    duty_ = settings.dutyPermille;
    color_ = color;
    lv_obj_invalidate(object_);
}
void GeneratorPreview::draw(lv_event_t *event) {
    auto &self = *static_cast<GeneratorPreview *>(lv_event_get_user_data(event));
    lv_area_t area;
    lv_obj_get_coords(self.object_, &area);
    const int width = lv_area_get_width(&area), height = lv_area_get_height(&area);
    if (height < 24 || width < 2) return;
    lv_draw_label_dsc_t label;
    ui::TextDirection::init(label);
    label.font = Elements::font(12);
    label.color = lv_color_hex(self.color_);
    if (!self.valid_) {
        // The main screen has a separate status line. The choice list only has this strip.
        if (self.shape_ == generator::Shape::Arbitrary && height < 50) {
            label.text = tr(TextId::MsgNoAwgWaveformLoaded);
            label.align = LV_TEXT_ALIGN_CENTER;
            area.y1 += (height - label.font->line_height) / 2;
            lv_draw_label(lv_event_get_layer(event), &label, &area);
        }
        return;
    }
    // The periods side by side, each at least MinimumPeriodWidth pixels wide (a narrow plot shows fewer).
    constexpr int MinimumPeriodWidth = 48;
    const unsigned fit = unsigned(std::max(1, width / MinimumPeriodWidth));
    const unsigned periods = std::max(1U, std::min(unsigned(self.periods_), fit));
    lv_area_t caption = {area.x1, area.y1, area.x2, area.y1 + 13};
    if (height >= 50) {
        label.text = tr(TextId::GeneratorPreview);
        TextDiagnostics::drawn("GeneratorPreview", label.text, label.font, width);
        lv_draw_label(lv_event_get_layer(event), &label, &caption);
        if (periods > 1 && Elements::textWidth(label.text) + 24 <= width) {
            label.text = periods == 3 ? "x3" : "x2";
            label.align = LV_TEXT_ALIGN_RIGHT;
            lv_draw_label(lv_event_get_layer(event), &label, &caption);
            label.align = LV_TEXT_ALIGN_LEFT;
        }
    }
    const bool footer = height >= 60;
    if (footer) {
        label.text = self.level_;
        label.color = lv_color_hex(0x94a3b8);
        lv_area_t areaFooter = {area.x1, area.y2 - 14, area.x2, area.y2};
        TextDiagnostics::drawn("GeneratorPreview", label.text, label.font, width);
        lv_draw_label(lv_event_get_layer(event), &label, &areaFooter);
    }
    const int top = area.y1 + (height < 50 ? 2 : 16), span = height < 50 ? height - 4 : height - (footer ? 37 : 18);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(self.color_);
    line.width = 1;
    line.opa = LV_OPA_20;
    line.p1 = {lv_value_precise_t(area.x1), lv_value_precise_t(top + span / 2)};
    line.p2 = {lv_value_precise_t(area.x2), line.p1.y};
    lv_draw_line(lv_event_get_layer(event), &line);
    line.opa = LV_OPA_COVER;
    if (periods > 1) { // A faint line where a period ends, under the curve.
        line.opa = LV_OPA_30;
        for (unsigned p = 1; p < periods; ++p) {
            const lv_value_precise_t x = lv_value_precise_t(area.x1 + int(p) * (width - 1) / int(periods));
            line.p1 = {x, lv_value_precise_t(top)};
            line.p2 = {x, lv_value_precise_t(top + span)};
            lv_draw_line(lv_event_get_layer(event), &line);
        }
        line.opa = LV_OPA_COVER;
    }
    // Each period: its columns' pairs at their left edges, the last held to the period's right edge,
    // then the step to the first (the next period's start: a table whose ends differ shows the jump).
    // Every value is drawn at every repeat, so a one-column spike or step stays on the plot.
    constexpr unsigned Period = 2 * Columns + 1;
    const unsigned total = periods * Period + 1, columns = periods * Columns;
    const auto at = [&](unsigned n) {
        const unsigned period = n / Period, k = n % Period;
        const unsigned column = period == periods ? columns : k < 2 * Columns ? period * Columns + k / 2 : (period + 1) * Columns;
        const uint16_t value = period == periods ? self.samples_[0] : k < 2 * Columns ? self.samples_[k] : self.samples_[2 * Columns - 1];
        return lv_point_precise_t{lv_value_precise_t(area.x1 + int(column) * (width - 1) / int(columns)),
                                  lv_value_precise_t(top + (1000 - value) * span / 1000)};
    };
    // Polylines of up to Chunk points, each starting at the last one's end: LVGL copies each one's
    // points, so one stack array (as for one period before). A point equal to the one before (a held
    // value, columns sharing a pixel) is left out.
    constexpr unsigned Chunk = Columns + 2;
    lv_point_precise_t points[Chunk];
    line.points = points;
    unsigned used = 0;
    const auto flush = [&] {
        line.point_cnt = int32_t(used);
        lv_draw_line(lv_event_get_layer(event), &line);
        points[0] = points[used - 1];
        used = 1;
    };
    for (unsigned n = 0; n < total; ++n) {
        const auto point = at(n);
        if (used && point.x == points[used - 1].x && point.y == points[used - 1].y) continue;
        points[used++] = point;
        if (used == Chunk) flush();
    }
    if (used > 1) flush();
}
} // namespace openosc::ui
