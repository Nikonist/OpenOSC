// The eye diagram (docs/EYE_DIAGRAM.md): its planes drawn straight into the layer's RGB565 buffer, as
// the waterfall's rows are (one synchronous software task, no LVGL object or task per pixel): the data's
// counts through the waterfall's colours, the clock channel's own trace in its colour under them, the
// traces that crossed the mask in white. Over them: the mask, the threshold, the sampling edge (clock
// modes), a line saying what the last record could not do or whether the mask passed, and a strip below
// with the bit rate, the samples a unit interval, the bits folded and the time a division.
#include "openosc/ui/scope/painter.hpp"
#include "openosc/data/decimal.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include "openosc/ui/scope/format.hpp"
#include "openosc/ui/scope/waterfall.hpp"
#include "src/draw/lv_draw_private.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace openosc::plot {
namespace {
constexpr uint16_t rgb565(uint32_t rgb) { return detail::rgb565(rgb); }
struct EyeTask {
    lv_draw_sw_callback_dsc_t descriptor{};
    EyeHistory::Planes planes; // Points into the persistence bitmap, which outlives the refresh.
    uint16_t data[EyeHistory::DataLevels]{}, clock[EyeHistory::ClockLevels]{}, hit = 0xffff;

    static void render(lv_draw_task_t *task, const lv_draw_sw_callback_dsc_t *descriptor) {
        const auto &self = *reinterpret_cast<const EyeTask *>(descriptor);
        auto *layer = task->target_layer;
        auto *buffer = layer->draw_buf;
        if (!buffer || buffer->header.cf != LV_COLOR_FORMAT_RGB565) return;
        const auto &p = self.planes;
        const auto &plot = task->area;
        const auto &bounds = layer->buf_area;
        const auto &clip = task->clip_area;
        const int left = std::max<int>(std::max<int>(clip.x1, bounds.x1) - plot.x1, 0);
        const int right = std::min<int>(std::min<int>(clip.x2, bounds.x2) - plot.x1, int(p.shown) - 1);
        const int top = std::max<int>(std::max<int>(clip.y1, bounds.y1) - plot.y1, 0);
        const int bottom = std::min<int>(std::min<int>(clip.y2, bounds.y2) - plot.y1, int(p.height) - 1);
        if (left > right || top > bottom) return;
        auto *line = static_cast<uint8_t *>(lv_draw_buf_goto_xy(buffer, uint32_t(plot.x1 + left - bounds.x1),
                                                                uint32_t(plot.y1 + top - bounds.y1)));
        const uint32_t stride = buffer->header.stride;
        for (int y = top; y <= bottom; ++y, line += stride) {
            auto *pixels = reinterpret_cast<uint16_t *>(line);
            uint16_t maskLeft = 1, maskRight = 0;
            p.mask(unsigned(y), maskLeft, maskRight);
            unsigned c = p.column(unsigned(left)); // The window repeats the plane: its columns wrap.
            for (int x = left; x <= right; ++x, c = c + 1 == p.width ? 0 : c + 1) {
                const unsigned level = p.level(c, unsigned(y));
                if (level) pixels[x - left] = c >= maskLeft && c <= maskRight ? self.hit : self.data[level];
                else if (const unsigned l = p.clockLevel(c, unsigned(y))) pixels[x - left] = self.clock[l];
            }
        }
    }
};
// The data's levels 1..15 through the waterfall's palette, from a dark blue up to red (white stays the mask's hits).
constexpr unsigned PaletteIndex(unsigned level) { return 10 + (level - 1) * 46 / (EyeHistory::DataLevels - 2); }
} // namespace

void Painter::eye() {
    const auto history = model_.eye();
    const auto planes = history.planes();
    const auto result = history.result();
    const auto &options = model_.options();
    const auto eyeOptions = options.eye();
    const int width = model_.viewport().width, height = model_.viewport().height;
    const int rows = int(EyeHistory::rows(unsigned(height)));
    const unsigned data = eyeOptions.channel & 1, clockInput = data ^ 1;
    if (planes.data && layer_->color_format == LV_COLOR_FORMAT_RGB565) {
        EyeTask task;
        task.planes = planes;
        for (unsigned l = 1; l < EyeHistory::DataLevels; ++l) task.data[l] = WaterfallPalette[PaletteIndex(l)];
        static constexpr uint8_t ClockShades[] = {0, 35, 60, 90};
        for (unsigned l = 1; l < EyeHistory::ClockLevels; ++l)
            task.clock[l] = rgb565(ColorShade::toward(palette_.channel(clockInput), palette_.background, ClockShades[l]));
        task.descriptor.base.dsc_size = sizeof(task);
        task.descriptor.render = EyeTask::render;
        const lv_area_t band{area_.x1, area_.y1, area_.x1 + int(planes.shown) - 1, area_.y1 + int(planes.height) - 1};
        lv_draw_sw_callback(layer_, &band, &task.descriptor);
        ++model_.statistics().drawBatches;
    }
    const uint32_t dataColor = palette_.channel(data);
    const int shown = planes.data ? int(planes.shown) : width;
    if (const int y = history.thresholdRow(); planes.data && y >= 0 && y < rows)
        line(0, y, shown - 1, y, dataColor, 140, true);
    if (const int x = history.edgeColumn(); planes.data && x >= 0 && x < shown)
        line(x, 0, x, rows - 1, palette_.readout, 200, true);
    int16_t mx[6], my[6];
    if (planes.data && history.maskCorners(mx, my)) {
        constexpr uint32_t MaskColor = 0xef4444;
        for (unsigned i = 0; i < 6; ++i) line(mx[i], my[i], mx[(i + 1) % 6], my[(i + 1) % 6], MaskColor);
    }
    // The status line: what the last record could not do, else the mask's verdict; a note beside it.
    const auto policy = ui::TextPolicy::faces(ui::Elements::font(12), ui::Elements::font(11));
    char message[192] = ""; // A Persian message takes three bytes a letter.
    bool warning = true;
    const i18n::Integer dataNumber{long(palette_.view.number(data))}, clockNumber{long(palette_.view.number(clockInput))};
    switch (result.status) {
    case EyeStatus::NoSignal: i18n::format<TextId::EyeNoSignal>(message, sizeof message, dataNumber); break;
    case EyeStatus::FewBits: i18n::copy(message, sizeof message, TextId::EyeFewBits); break;
    case EyeStatus::NoClock: i18n::format<TextId::EyeNoClock>(message, sizeof message, clockNumber); break;
    case EyeStatus::Undersampled: i18n::copy(message, sizeof message, TextId::EyeUndersampled); break;
    case EyeStatus::Unstable: i18n::copy(message, sizeof message, TextId::EyeUnstable); break;
    case EyeStatus::Waiting: i18n::copy(message, sizeof message, TextId::EyeWaiting); warning = false; break;
    default:
        warning = false;
        if (result.beyondBandwidth) { i18n::copy(message, sizeof message, TextId::EyeBandwidth); warning = true; }
        else if (result.edgesUnresolved) i18n::copy(message, sizeof message, TextId::EyeFastEdges);
        else if (result.phaseGaps) i18n::copy(message, sizeof message, TextId::EyePhaseGaps);
        else if (result.fewSamples) i18n::copy(message, sizeof message, TextId::EyeFewSamples);
        break;
    }
    // The generator note and frequency counter are LVGL children drawn above this layer.
    // Keep their row clear, even when either overlay is toggled on a held record.
    int x = 3, statusY = 2 + std::max(counterHeight_, noteHeight_);
    if (result.maskTested && planes.data && result.status == EyeStatus::Locked) { // PASS or FAIL and the hits.
        char verdict[32];
        const auto hits = long(std::min(result.maskHits + 0.5, 2147483647.0));
        if (hits) std::snprintf(verdict, sizeof verdict, "%s %ld", tr(TextId::EyeFail), hits);
        else std::snprintf(verdict, sizeof verdict, "%s", tr(TextId::EyePass));
        constexpr uint32_t Pass = 0x16a34a, Fail = 0xdc2626;
        tag(verdict, x, statusY, 0xffffff, hits ? Fail : Pass);
        x += ui::Elements::textWidth(verdict) + 8;
    }
    if (message[0] && x > 3 && ui::Elements::textWidth(message) > width - x - 4) {
        x = 3;
        statusY += LabelBox::Height;
    }
    if (message[0] && width - x > 24) {
        const auto fitted = ui::TextFit::choose(ui::TextCandidates::of(message), policy, width - x - 4, LabelBox::Height);
        if (fitted.fits())
            text(fitted.text, x, statusY, warning ? 0xfbbf24 : palette_.readout, fitted.width + 2, true, fitted.face ? 11 : 12);
    }
    // The strip: the bit rate on the left, the time a division on the right, samples a UI and bits between,
    // in a panel framed as the footer's are. Without them (nothing folded yet) the graticule stays whole.
    if (rows == height || layer_->_clip_area.y2 < area_.y1 + rows || !planes.data || !(result.bitRate > 0)) return;
    {
        lv_draw_rect_dsc_t panel;
        lv_draw_rect_dsc_init(&panel);
        panel.bg_color = lv_color_hex(palette_.background);
        panel.bg_opa = LV_OPA_COVER;
        panel.border_color = lv_color_hex(palette_.grid);
        panel.border_width = 1;
        panel.border_opa = LV_OPA_COVER;
        panel.radius = 2; // As FooterPanel draws its own.
        const lv_area_t box{area_.x1 + 1, area_.y1 + rows + 1, area_.x2 - 1, area_.y2 - 1};
        lv_draw_rect(layer_, &panel, &box);
    }
    char rate[24], division[24], middle[40], spu[16], bits[16];
    Format::quantity(result.bitRate, "b/s", rate, sizeof rate, 5);
    char perDivision[20];
    Format::quantity(eyeOptions.window / result.bitRate / PlotFrame::HorizontalDivisions, "s", perDivision, sizeof perDivision, 3);
    std::snprintf(division, sizeof division, "%s/div", perDivision);
    { // No float printf in the firmware (newlib-nano).
        const size_t used = Decimal::fixed(result.samplesPerUi, result.samplesPerUi < 10 ? 1 : 0, spu, sizeof spu);
        std::snprintf(spu + used, sizeof spu - used, " Sa/UI");
    }
    Format::quantity(result.uis, "", bits, sizeof bits, 3);
    std::snprintf(middle, sizeof middle, "%s  %s UI", spu, bits);
    const int y = rows + 1;
    const int rw = ui::Elements::textWidth(rate) + 2, dw = ui::Elements::textWidth(division) + 2;
    if (rw + dw + 12 > width) return;
    text(rate, 3, y, palette_.readout, rw);
    text(division, width - dw - 3, y, palette_.readout, dw);
    const int room = width - rw - dw - 16;
    for (const char *candidate : {static_cast<const char *>(middle), static_cast<const char *>(spu)}) {
        const int mw = ui::Elements::textWidth(candidate, 11) + 2;
        if (mw > room) continue;
        text(candidate, rw + 8 + (room - mw) / 2, y, ColorShade::toward(palette_.readout, palette_.background, 70), mw, false, 11);
        break;
    }
}
} // namespace openosc::plot
