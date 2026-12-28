// The FFT waterfall (GitHub #571): its rows of levels drawn straight into the layer's RGB565 buffer
// through WaterfallPalette, the sweep marker under the newest row, and a strip below them with the
// frequency span, the caption and a tick at each division. One synchronous software task draws the
// rows, as the density plane does: no LVGL task per pixel or row, and no DMA2D register use outside
// LVGL's own queue. A new row repaints only its band (WaveformWidget::invalidateRows).
#include "openosc/ui/scope/painter.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/scope/format.hpp"
#include "openosc/i18n/text.hpp"
#include "src/draw/lv_draw_private.h"
#include <algorithm>
#include <cstdio>

namespace openosc::plot {
namespace {
struct WaterfallTask {
    lv_draw_sw_callback_dsc_t descriptor{};
    WaterfallHistory history; // Points into the persistence bitmap, which outlives the refresh.
    uint16_t width = 0;
    const uint16_t *colors = WaterfallPalette.data();
    uint8_t mask = WaterfallHistory::Levels - 1;
    bool video = false; // Decoded colour video: pixel pairs (VideoColour) through VideoColourPalette.

    explicit WaterfallTask(const WaterfallHistory &rows, unsigned columns) : history(rows), width(uint16_t(columns)) {}
    static void render(lv_draw_task_t *task, const lv_draw_sw_callback_dsc_t *descriptor) {
        const auto &self = *reinterpret_cast<const WaterfallTask *>(descriptor);
        auto *layer = task->target_layer;
        auto *buffer = layer->draw_buf;
        if (!buffer || buffer->header.cf != LV_COLOR_FORMAT_RGB565) return;
        const auto &plot = task->area;
        const auto &bounds = layer->buf_area;
        const auto &clip = task->clip_area;
        const int width = std::min<int>(self.width, int(self.history.width()));
        const int left = std::max<int>(std::max<int>(clip.x1, bounds.x1) - plot.x1, 0);
        const int right = std::min<int>(std::min<int>(clip.x2, bounds.x2) - plot.x1, width - 1);
        const int top = std::max<int>(std::max<int>(clip.y1, bounds.y1) - plot.y1, 0);
        const int bottom = std::min<int>(std::min<int>(clip.y2, bounds.y2) - plot.y1, int(self.history.count()) - 1);
        if (left > right || top > bottom) return;
        auto *line = static_cast<uint8_t *>(lv_draw_buf_goto_xy(buffer, uint32_t(plot.x1 + left - bounds.x1),
                                                                uint32_t(plot.y1 + top - bounds.y1)));
        const uint32_t stride = buffer->header.stride;
        for (int y = top; y <= bottom; ++y, line += stride) {
            const uint8_t *row = self.history.row(unsigned(y));
            if (!row) continue;
            auto *pixels = reinterpret_cast<uint16_t *>(line);
            if (self.video) {
                for (int x = left; x <= right; ++x) {
                    const int pair = x & ~1;
                    const unsigned u = row[pair] & 7U, v = (pair + 1 < width ? row[pair + 1] : row[pair]) & 7U;
                    pixels[x - left] = VideoColourPalette[unsigned(row[x] >> 3) << 6 | u << 3 | v];
                }
                continue;
            }
            for (int x = left; x <= right; ++x) pixels[x - left] = self.colors[row[x] & self.mask];
        }
    }
};
} // namespace

void Painter::rows() {
    const auto history = model_.waterfall();
    const int width = model_.viewport().width, height = model_.viewport().height;
    const int rows = int(WaterfallHistory::rows(unsigned(height)));
    if (history.count() && layer_->color_format == LV_COLOR_FORMAT_RGB565) {
        WaterfallTask task(history, unsigned(width));
        const auto kind = model_.options().mapRows();
        if (model_.options().mode == Mode::Video && (kind == MapRows::Pal || kind == MapRows::Ntsc)) {
            const bool colour = model_.mapVideoLines() && (history.key().bins & 0x80U);
            task.colors = GrayPalette.data();
            task.video = colour;
        }
        task.descriptor.base.dsc_size = sizeof(task);
        task.descriptor.render = WaterfallTask::render;
        // Video: the picture keeps its rows and stands in the middle of the plot (no strip under it).
        const int top = area_.y1 + (model_.options().mode == Mode::Video ? (height - rows) / 2 : 0);
        const lv_area_t band{area_.x1, top, area_.x2, top + int(history.height()) - 1};
        lv_draw_sw_callback(layer_, &band, &task.descriptor);
        ++model_.statistics().drawBatches;
        const int marker = int(history.head());
        if (marker < rows && !model_.options().mapSlices()) line(0, marker, width - 1, marker, palette_.readout); // Slices: a whole picture.
    }
}
void Painter::waterfall() {
    rows();
    const int width = model_.viewport().width, height = model_.viewport().height;
    const int rows = int(WaterfallHistory::rows(unsigned(height)));
    if (!model_.spectrum().valid) { unavailable(); return; }
    if (rows == height || layer_->_clip_area.y2 < area_.y1 + rows) return;
    fill({area_.x1, area_.y1 + rows, area_.x2, area_.y2}, palette_.background);
    const auto &options = model_.options();
    if (options.grid != Grid::None && options.gridBrightness) {
        const uint32_t tick = ColorShade::toward(palette_.grid, palette_.background, options.gridBrightness);
        for (int i = 0; i <= PlotFrame::HorizontalDivisions; ++i) {
            const int x = i * (width - 1) / PlotFrame::HorizontalDivisions;
            line(x, rows, x, rows + 2, tick);
        }
    }
    char low[24], high[24], caption[64];
    Format::quantity(model_.spectrumFrequency(0), "Hz", low, sizeof low);
    Format::quantity(model_.spectrumFrequency(1000), "Hz", high, sizeof high);
    const int lw = ui::Elements::textWidth(low) + 2, hw = ui::Elements::textWidth(high) + 2, y = rows + 2;
    if (lw + hw + 8 > width) return;
    text(low, 2, y, palette_.readout, lw, true);
    text(high, width - hw - 2, y, palette_.readout, hw, true);
    unsigned size = 12;
    const int room = width - lw - hw - 16;
    if (const int w = spectrumCaption("", caption, sizeof caption, room, size))
        text(caption, std::clamp((width - w) / 2, lw + 8, width - hw - 8 - w), y, palette_.channel(options.spectrum.channel), w, true, size);
}
// The Map: the rows, then the strip with the channel shown at the left, the time across the plot at
// the right and a tick at each division (the trigger's column gets a taller one).
void Painter::map() {
    rows();
    // Video: no strip under the picture (its details are in the readout cards); the picture keeps its rows.
    if (model_.options().mode == Mode::Video) return;
    const unsigned c = model_.mapChannel();
    if (c > 1) { unavailable(); return; }
    const int width = model_.viewport().width, height = model_.viewport().height;
    const int rows = int(WaterfallHistory::rows(unsigned(height)));
    if (rows == height || layer_->_clip_area.y2 < area_.y1 + rows) return;
    fill({area_.x1, area_.y1 + rows, area_.x2, area_.y2}, palette_.background);
    const auto &options = model_.options();
    if (options.grid != Grid::None && options.gridBrightness) {
        const uint32_t tick = ColorShade::toward(palette_.grid, palette_.background, options.gridBrightness);
        for (int i = 0; i <= PlotFrame::HorizontalDivisions; ++i) {
            const int x = i * (width - 1) / PlotFrame::HorizontalDivisions;
            line(x, rows, x, rows + 2, tick);
        }
    }
    const int trigger = model_.triggerX();
    const bool slices = options.mapSlices();
    if (!slices && model_.metadata().triggered && trigger >= 0 && trigger < width) line(trigger, rows, trigger, rows + 4, palette_.readout);
    char name[8], span[48];
    std::snprintf(name, sizeof name, "CH%u", c + 1);
    if (options.mode == Mode::Video) name[0] = 0; // The Video view: the channel is on the F2 card.
    const double rate = model_.metadata().samplesPerSecond.value();
    const double seconds = rate > 0 ? double(model_.viewport().spanQ16) / 65536.0 / rate / PlotFrame::HorizontalDivisions : 0;
    if (slices) { // The rows (video: the field's lines) and the time each covers: "159x64us", "305x64.1us".
        char each[16];
        const double row = model_.mapRowSeconds();
        const unsigned video = model_.mapVideoLines(), shown = video ? video : model_.waterfall().count();
        // Video: the lines of a field the record held, "79/312x63.71us" when it held less than one; "B/W"
        // when colour was asked for but not decoded (too few samples a carrier cycle).
        const unsigned field = model_.mapVideoField();
        char lines[24];
        if (video && video < field) std::snprintf(lines, sizeof lines, "%u/%u", video, field);
        else std::snprintf(lines, sizeof lines, "%u", shown);
        if (row > 0 && Format::quantity(row, "s", each, sizeof each, video ? 4 : 3))
            std::snprintf(span, sizeof span, "%s%s\xc3\x97%s",
                          !video || !options.mapColour()               ? ""
                          : !(model_.waterfall().key().bins & 0x80U)   ? "B/W "
                          : model_.waterfall().key().bins & 1U << 24 ? "SECAM "
                                                                       : "",
                          lines, each);
        else span[0] = 0;
    } else if (seconds > 0) Format::quantity(seconds, "s/div", span, sizeof span); else span[0] = 0;
    // Video: the system and scan of the picture drawn, in the middle: "PAL - Interlaced", "NTSC -
    // Progressive" ("PAL/SECAM" for 625 lines whose colour was not decoded).
    char system[64] = "";
    if (slices && model_.mapVideoLines()) {
        const char *standard = model_.mapVideoNtsc() ? "NTSC"
                               : model_.mapVideoSecam() ? "SECAM"
                               : (model_.waterfall().key().bins & 0x80U) ? "PAL"
                                                                          : "PAL/SECAM";
        std::snprintf(system, sizeof system, "%s - %s", standard,
                      tr(model_.mapVideoInterlaced() ? TextId::ControlsVideoInterlaced : TextId::ControlsVideoProgressive));
    }
    const int nw = ui::Elements::textWidth(name) + 2, sw = ui::Elements::textWidth(span) + 2, y = rows + 2;
    if (nw + sw + 8 > width) return;
    if (name[0]) text(name, 2, y, palette_.channel(c), nw, true);
    if (span[0]) text(span, width - sw - 2, y, palette_.readout, sw, true);
    // In the middle, or in the middle of the room between both when the middle is too close to one.
    const int cw = system[0] ? ui::Elements::textWidth(system) + 2 : 0, room = width - sw - 2 - (nw + 2);
    int cx = (width - cw) / 2;
    if (cx < nw + 6 || cx + cw + 4 > width - sw - 2) cx = nw + 2 + (room - cw) / 2;
    if (cw && cw + 8 <= room) text(system, cx, y, 0xffffff, cw, true);
}
} // namespace openosc::plot
