#include "openosc/ui/scope/painter.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/render_idle.hpp"
#include "openosc/ui/components/elements.hpp"
#include "trace_geometry.hpp"
#include "src/draw/lv_draw_private.h"
#include <algorithm>
#include <cstdio>

namespace openosc::plot {
namespace {
static_assert(LV_USE_OS == LV_OS_NONE);

struct TraceTask {
    lv_draw_sw_callback_dsc_t descriptor{};
    const Trace *trace;
    Statistics *statistics;
    uint32_t color;
    unsigned columns;
    Style style;
    bool center;
    int16_t offset;
    ColumnMap at;
    RowMap rows;

    // Release the two path buffers before entering the render idle service.
    __attribute__((noinline)) void draw(lv_draw_task_t *task) const {
        auto origin = task->area;
        origin.y1 += offset;
        Path path(task, origin, color, *statistics);
        Path extrema(task, origin, color, *statistics);
        traceGeometry(*trace, columns, style, center, at, rows, path, extrema);
    }

    static void render(lv_draw_task_t *task, const lv_draw_sw_callback_dsc_t *descriptor) {
        reinterpret_cast<const TraceTask *>(descriptor)->draw(task);
#if defined(OPENOSC_APPLICATION)
        RenderIdle::run(lv_tick_get());
#endif
    }
};
} // namespace

void Painter::trace(const Trace &trace, uint32_t color, uint8_t opacity, unsigned width, Style style,
                    int offset, bool center, const ColumnMap &at, const RowMap &rows) {
    if (!trace.enabled || !opacity)
        return;
    if (width == 1 && opacity == LV_OPA_COVER && layer_->color_format == LV_COLOR_FORMAT_RGB565) {
        // The projected trace stays alive and stable throughout this refresh.
        TraceTask task{{}, &trace, &model_.statistics(), color, model_.viewport().width, style, center, int16_t(offset), at, rows};
        task.descriptor.base.dsc_size = sizeof(task);
        task.descriptor.render = TraceTask::render;
        lv_draw_sw_callback(layer_, &area_, &task.descriptor);
        return;
    }
    queueTrace(trace, color, opacity, width, style, offset, center, at, rows);
}

// Submission can dispatch the callback immediately. Keep the queued path
// buffers off that call stack when the callback path is selected.
__attribute__((noinline)) void Painter::queueTrace(const Trace &trace, uint32_t color, uint8_t opacity,
                                                   unsigned width, Style style, int offset, bool center,
                                                   const ColumnMap &at, const RowMap &rows) {
    auto origin = area_;
    origin.y1 += offset;
    Path path(layer_, origin, color, opacity, width, model_.statistics());
    Path extrema(layer_, origin, color, opacity, width, model_.statistics());
    traceGeometry(trace, model_.viewport().width, style, center, at, rows, path, extrema);
}
// Out of line: its path buffer stays off WaveformWidget::draw's frame, which the spectrum's queued
// trace and a draw wait run under.
__attribute__((noinline)) void Painter::xy(const Point *points, unsigned count, uint32_t color, uint8_t opacity,
                                           unsigned width, Style style) {
    if (!opacity)
        return;
    Path path(layer_, area_, color, opacity, width, model_.statistics());
    xyGeometry(points, count, style, path);
}
void Painter::traces() {
    const auto &o = model_.options();
    const auto &s = model_.storage();
    if (o.persistenceMs) persistence();
    if (o.mode == Mode::XY) {
        if (!model_.xyCount()) {
            text(tr(TextId::PlotXyNeedsBoth), 8, 18, palette_.readout, 180);
            return;
        }
        if (o.glow) glow(0);
        xy(s.xy, model_.xyCount(), traceColor(0), o.channels[0].opacity, o.channels[0].width, o.style); // CH1's trace.
        return;
    }
    if (model_.hasReference())
        trace(s.reference, palette_.reference, 160, 1, s.reference.sparsePoints ? Style::Points : Style::Vectors,
              model_.referenceOffset(), true);
    // Each layer back to front: the selected channel last, over the other.
    const auto order = model_.traceOrder();
    const ColumnMap at = model_.columnMap(); // A new window clears the reference and the peaks.
    if (o.glow)
        for (const unsigned c : order)
            if (c < 2 && !densityShown(c)) glow(c);
    for (const unsigned c : order) {
        if (c == MathView::TraceIndex) {
            if (o.showsMath()) trace(s.traces[c], palette_.math, 220, 1, o.style, 0, false, at);
            continue;
        }
        const auto &channel = o.channels[c];
        const uint32_t color = traceColor(c);
        const int offset = model_.positionOffset(c);
        if (o.peakHold)
            trace(s.peaks[c], color, 65U * channel.opacity / 255, 1, Style::Envelope, offset);
        // A graded channel is its density, the newest record included; with none yet (cleared by a
        // change of the view, or held before a record), its trace.
        if (densityShown(c)) density(c);
        else trace(s.traces[c], color, channel.opacity, channel.width, o.style, offset, false, at, model_.rowMap(c));
    }
    if (o.showsMath() && !s.traces[MathView::TraceIndex].enabled) { // Why, for the advanced operations.
        const auto issue = model_.mathIssue();
        const TextId id = issue == MathIssue::Cutoff ? TextId::PlotMathCutoff :
                          issue == MathIssue::Period ? TextId::PlotMathPeriod : TextId::PlotMathUnavailable;
        const int top = std::max(counterHeight_, noteHeight_);
        const int width = model_.viewport().width - 16 - (model_.hasReference() && !top ? 28 : 0);
        const char *hint = tr(id);
        if (ui::Elements::textWidth(hint, 12) > width) hint = tr(id, i18n::Variant::Short);
        text(hint, 8, 3 + top, palette_.math, width);
    }
    if (model_.hasReference())
        text("REF", model_.viewport().width - 28, 3, palette_.reference, 28);
    if (o.averaging > 1)
        text("AVG", 8, model_.viewport().height - 14 - bottomInset_, palette_.readout, 30);
    filterTags(o.averaging > 1);
}
// Channel > Filter: over the bottom left, each filtered channel's filter in its colour ("CH1 Low-pass
// 1 kHz"), or why it does not apply to this view.
void Painter::filterTags(bool averaging) {
    const auto &filters = model_.filters();
    if (!filters.any() || !filters.details()) return; // Analyze > Display > Show filter details.
    const auto &s = model_.storage();
    const int width = model_.viewport().width - 16;
    int y = model_.viewport().height - 14 - bottomInset_ - (averaging ? 14 : 0);
    for (unsigned slot = 2; slot-- > 0;) { // CH2's slot above CH1's.
        const unsigned c = palette_.view.input(slot);
        const auto &filter = filters.channels[c];
        if (!filter.on() || !s.traces[c].enabled) continue;
        char tag[96];
        const auto issue = model_.filterIssue(c);
        const i18n::Integer number{long(palette_.view.number(c))};
        if (issue == MathIssue::Cutoff || issue == MathIssue::Period) {
            const auto variant = [&](i18n::Variant v) {
                if (issue == MathIssue::Cutoff) i18n::format<TextId::PlotFilterCutoff>(tag, sizeof tag, v, number);
                else i18n::format<TextId::PlotFilterPeriod>(tag, sizeof tag, v, number);
            };
            variant(i18n::Variant::Full);
            if (ui::Elements::textWidth(tag, 12) > width) variant(i18n::Variant::Short);
        } else {
            char name[64];
            describeFilter(filter, name, sizeof name);
            std::snprintf(tag, sizeof tag, "CH%u %s", palette_.view.number(c), name);
        }
        text(tag, 8, y, traceColor(c), width);
        y -= 14;
    }
}
} // namespace openosc::plot
