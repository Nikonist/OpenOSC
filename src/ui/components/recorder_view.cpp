#include "openosc/ui/components/recorder_view.hpp"
#include "openosc/ui/components/battery_indicator.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/function_symbols.hpp"
#include "openosc/settings/color_value.hpp"
#include "openosc/ui/components/session_trend.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include "openosc/ui/scope/format.hpp"
#include "openosc/ui/text_direction.hpp"
#include "openosc/data/decimal.hpp"
#include "openosc/input/gestures.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace openosc::ui {
namespace {
using Phase = RecorderFrame::Phase;
using Browser = RecorderFrame::Browser;
using T = TextId;
constexpr int Left = 6, Right = 313, Top = 51, Bottom = 163;
// Map the same time bins as the file reader and cursor onto the full plot.
// Consecutive edges partition every pixel, including the last bin.
constexpr int edge(unsigned bin) {
    return Left + int(bin * (Right - Left + 1) / TrendGraph::Columns);
}
static_assert(Right - Left + 1 >= TrendGraph::Columns);
constexpr uint32_t Recording = 0xe93946, Stopped = 0x2762ad;
static_assert(KeyGestures::HoldMs == 1000, "The F3 card names the hold that starts a file: 1 s");
void fill(lv_layer_t *layer, int x, int y, int w, int h, uint32_t ink) {
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = lv_color_hex(ink);
    lv_area_t area{x, y, x + w - 1, y + h - 1};
    lv_draw_rect(layer, &rect, &area);
}
// `optional`: left out when no version of it fits, for a box that depends on what else its line holds.
void label(lv_layer_t *layer, TextRef text, int x, int y, int width, uint32_t ink,
           unsigned size = 12, lv_text_align_t align = LV_TEXT_ALIGN_LEFT, bool optional = false) {
    if (text.empty()) return;
    const auto fit = TextFit::choose(TextCandidates::of(text), TextPolicy::faces(Elements::font(size), Elements::font(12)), width, 32);
    if (optional && !fit.fits()) return;
    TextDiagnostics::drawn("Recorder", fit.text, fit.font, width);
    lv_draw_label_dsc_t d;
    TextDirection::init(d);
    d.font = fit.font;
    d.color = lv_color_hex(ink);
    d.text = fit.text;
    d.text_local = 1;
    d.align = align;
    const int top = y - d.font->line_height / 2;
    lv_area_t area{x, top, x + width - 1, top + d.font->line_height - 1};
    lv_draw_label(layer, &d, &area);
}
void number(double v, const char *unit, char *buffer, size_t size, unsigned digits) {
    if (!std::strcmp(unit, "degC")) {
        char value[24];
        if (Decimal::fixed(v, digits == 3 ? 0 : 2, value, sizeof value)) {
            std::snprintf(buffer, size, "%s °C", value);
            return;
        }
    }
    if (!plot::Format::quantity(v, unit, buffer, size, digits)) std::snprintf(buffer, size, "--");
}
uint32_t traceColor(const Theme &t, const RecorderFrame &f) {
    return f.meter ? t.math : !std::strcmp(f.input, "CH2") ? t.channel2 : t.channel1;
}
}
void RecorderView::create(const Theme &theme) {
    theme_ = &theme;
    root_ = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(root_);
    lv_obj_set_size(root_, 320, 240);
    lv_obj_set_scrollable(root_, false);
    lv_obj_set_style_bg_color(root_, lv_color_hex(theme.background), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(root_, draw, LV_EVENT_DRAW_MAIN, this);
}
void RecorderView::destroy() {
    if (root_) lv_obj_delete(root_);
    root_ = nullptr;
}
void RecorderView::show(const RecorderFrame &frame) {
    frame_ = frame;
    lv_obj_move_foreground(root_);
    lv_obj_invalidate(root_);
}
void RecorderView::draw(lv_event_t *event) {
    auto &self = *static_cast<RecorderView *>(lv_event_get_user_data(event));
    auto *layer = lv_event_get_layer(event);
    self.header(layer);
    self.graph(layer);
    self.footer(layer);
}
// The top line, left to right: the state (two badges while a live graph is frozen), the title, the
// DMM's voltage warning, the count of values, the elapsed time and the battery. The title has what the
// others leave: every language's fits beside one badge with the warning or beside two badges, and it
// is left out where both take its room.
void RecorderView::header(lv_layer_t *layer) const {
    const auto &f = frame_;
    const Theme &t = *theme_;
    const bool rec = f.phase == Phase::Recording, held = f.phase == Phase::Held;
    const bool busy = f.phase == Phase::Saving || f.phase == Phase::Loading;
    const auto color = traceColor(t, f);
    fill(layer, 0, 0, 320, 21, t.panel);
    const char *state = f.browsing() ? "CSV" : rec ? "REC" : (held || f.phase == Phase::SourceHeld) ? "HOLD" : busy ? "..." : f.phase == Phase::Failed ? "ERR" : "LIVE";
    const auto badge = [&](int x, int width, const char *text, uint32_t ink) {
        fill(layer, x, 2, width, 17, ink);
        label(layer, text, x, 10, width, 0xffffff, 12, LV_TEXT_ALIGN_CENTER);
        return x + width;
    };
    const uint32_t stateInk = rec || f.phase == Phase::Failed ? Recording : Stopped;
    // REC stays beside HOLD while the frozen graph is read: the file goes on (GitHub #681).
    const int badges = f.frozen && !f.browsing() ? badge(badge(3, 29, state, stateInk) + 2, 34, "HOLD", Stopped) : badge(3, 44, state, stateInk);
    constexpr int CountX = 149, CountWidth = 47, WarningWidth = 19, TimeX = 198, TimeWidth = 64;
    const int titleX = badges + 5, titleEnd = CountX - 3 - (f.warning ? WarningWidth + 2 : 0);
    label(layer, T::Recorder, titleX, 10, titleEnd - titleX, t.foreground, 14, LV_TEXT_ALIGN_LEFT, true);
    if (f.warning) FunctionSymbols::danger(layer, CountX - 2 - WarningWidth, 1, WarningWidth);
    char buffer[56];
    if (f.count) {
        std::snprintf(buffer, sizeof buffer, "%lu", static_cast<unsigned long>(f.count));
        label(layer, buffer, CountX, 10, CountWidth, t.muted, 12, LV_TEXT_ALIGN_RIGHT);
    }
    battery(layer);
    if (f.browsing()) return;
    if (f.phase == Phase::SourceHeld) {
        label(layer, f.input, 6, 37, 48, color, 14);
        return;
    }
    SessionTrendView::time(f.elapsed, false, buffer, sizeof buffer);
    label(layer, buffer, TimeX, 10, TimeWidth, t.foreground, 14, LV_TEXT_ALIGN_RIGHT);
    label(layer, f.input, 6, 37, 48, color, 14);
    label(layer, f.field, 57, 37, 75, t.foreground, 14);
    if (busy) std::snprintf(buffer, sizeof buffer, "%u%%", f.progress);
    else if (f.status == dmm::LogStatus::Ok) {
        number(f.low, f.unit, buffer, sizeof buffer, 5);
        if (f.high != f.low) {
            char a[20], b[20];
            number(f.low, f.unit, a, sizeof a, 4);
            number(f.high, f.unit, b, sizeof b, 4);
            std::snprintf(buffer, sizeof buffer, "%s .. %s", a, b);
        }
    } else std::snprintf(buffer, sizeof buffer, "%s", f.status == dmm::LogStatus::Overload ? "OL" : "--");
    const bool liveWarning = f.warning && f.meter && (f.phase == Phase::Ready || rec) && !f.frozen;
    const auto ink = liveWarning ? ColorValue::named(f.warningColor).resolve(color) : color;
    label(layer, buffer, 132, 36, 182, ink, 24, LV_TEXT_ALIGN_RIGHT);
}
// The status bar's icon drawn on this screen's own layer, then the percentage. Red when the cell is
// low, a plus on external power while it charges (BatteryReadout).
void RecorderView::battery(lv_layer_t *layer) const {
    const auto &state = frame_.battery;
    constexpr int X = 265, Y = 5, BodyWidth = 13, BodyHeight = 10, TextX = 282, TextWidth = 33; // "100%" is 32 px.
    const uint32_t ink = state.low ? BatteryReadout::Alert : BatteryReadout::Outline;
    fill(layer, X, Y, BodyWidth, BodyHeight, ink);
    fill(layer, X + 1, Y + 1, BodyWidth - 2, BodyHeight - 2, theme_->panel);
    fill(layer, X + BodyWidth, Y + 3, 2, 4, ink);
    const int level = int(BatteryReadout::bars(state)) * (BodyWidth - 4) / int(BatteryReadout::Bars);
    if (level) fill(layer, X + 2, Y + 2, level, BodyHeight - 4, state.low ? BatteryReadout::Alert : BatteryReadout::Fill);
    label(layer, BatteryReadout::symbol(state), X, Y + BodyHeight / 2, BodyWidth, ink, 12, LV_TEXT_ALIGN_CENTER);
    char text[8];
    if (BatteryReadout::percentKnown(state)) std::snprintf(text, sizeof text, "%u%%", state.percent);
    else if (BatteryReadout::charging(state)) *text = 0; // The plus says it.
    else std::snprintf(text, sizeof text, "--%%");
    label(layer, text, TextX, 10, TextWidth, ink, 12, LV_TEXT_ALIGN_RIGHT);
}
void RecorderView::graph(lv_layer_t *layer) const {
    const auto &f = frame_;
    const auto &t = *theme_;
    const auto color = traceColor(t, f);
    if (f.browsing()) {
        label(layer, "/openosc/LOGS", 10, 37, 296, t.muted, 14);
        if (f.browser != Browser::List) {
            const bool single = f.browser == Browser::Delete;
            fill(layer, 6, 67, 308, 92, t.panel);
            fill(layer, 6, 67, 3, 92, Recording);
            label(layer, single ? T::MsgDelete : T::LogDeleteAll, 12, 93, 296, t.foreground, 24, LV_TEXT_ALIGN_CENTER);
            char detail[96];
            if (f.browser == Browser::Clearing)
                i18n::format<T::LogDeleted>(detail, sizeof detail, i18n::Integer(f.progress), i18n::Integer(f.count));
            else if (!single)
                i18n::format<T::LogDeleteNotice>(detail, sizeof detail, i18n::Integer(f.count), "REC#####.CSV / .TMP");
            label(layer, single ? f.files[f.selected] : detail, 12, 131, 296, t.accent, 14, LV_TEXT_ALIGN_CENTER);
            return;
        }
        if (f.message) label(layer, f.message, 8, f.count ? 194 : 115, 304, f.count ? Recording : t.foreground, 14, LV_TEXT_ALIGN_CENTER);
        for (unsigned i = 0; i < f.Page && f.files[i]; ++i) {
            const int y = 52 + 27 * i;
            fill(layer, 6, y, 308, 25, i == f.selected ? t.panel : t.background);
            if (i == f.selected) fill(layer, 6, y, 3, 25, t.accent);
            label(layer, f.files[i], 16, y + 12, 296, i == f.selected ? t.accent : t.foreground, 14);
        }
        return;
    }
    for (int i = 0; i <= 4; ++i) {
        fill(layer, Left, Top + i * (Bottom - Top) / 4, Right - Left + 1, 1, t.grid);
        fill(layer, Left + i * (Right - Left) / 4, Top, 1, Bottom - Top + 1, t.grid);
    }
    const auto *g = f.graph;
    char text[32];
    if (g) {
        float min = 0, max = 0;
        const bool values = g->range(min, max);
        const double span = double(max) - min;
        const double midpoint = (double(max) + min) * .5;
        // Leave a line of text inside each edge, even on dense sweeps where
        // there is no clear horizontal space between the vertical transitions.
        constexpr int scaleHeight = 15;
        const double pixelsPerUnit = span > 0 ? (Bottom - Top - 2 * scaleHeight) / span : 0;
        const auto y = [&](double v) {
            return (Top + Bottom) / 2 - int(std::lround((v - midpoint) * pixelsPerUnit));
        };
        const bool cursor = f.phase == Phase::Held || f.frozen;
        const int cursorX = edge(f.cursor);
        if (values) {
            constexpr int width = 76, inset = 5;
            const bool right = cursor && cursorX <= Left + inset + width;
            const int x = right ? Right - inset - width + 1 : Left + inset;
            const auto scale = [&](float v, int center) {
                number(v, f.unit, text, sizeof text, 3);
                label(layer, text, x, center, width, t.muted, 12, right ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT);
            };
            if (min == max) scale(max, y(max) - 11);
            else {
                scale(max, Top + scaleHeight / 2 + 1);
                scale(min, Bottom - scaleHeight / 2 - 1);
            }
        }
        // Each bin already spans the values held during its time. Join adjacent levels
        // at the later column only, never interpolate through a missing sample.
        int previousTop = 0, previousBottom = 0;
        bool join = false;
        for (unsigned i = 0; i < TrendGraph::Columns; ++i) {
            const auto &bin = g->column(i);
            const int x = edge(i), width = edge(i + 1) - x;
            const bool gap = bin.flags & (TrendBin::Overload | TrendBin::Gap);
            if (bin.value()) {
                const int top = y(bin.maximum), bottom = y(bin.minimum);
                const int hi = join && !gap ? std::min(top, previousBottom) : top;
                const int lo = join && !gap ? std::max(bottom, previousTop) : bottom;
                if (hi == top && lo == bottom) fill(layer, x, top, width, bottom - top + 1, color);
                else {
                    fill(layer, x, hi, 1, lo - hi + 1, color);
                    if (width > 1) fill(layer, x + 1, top, width - 1, bottom - top + 1, color);
                }
                previousTop = top;
                previousBottom = bottom;
            }
            if (gap) fill(layer, x, bin.flags & TrendBin::Overload ? Top : Bottom - 1, width, 2, Recording);
            join = bin.value() && !gap;
        }
        if (cursor) {
            for (int j = Top; j < Bottom; j += 6) fill(layer, cursorX, j, 1, 3, t.cursor);
            fill(layer, cursorX - 2, Top - 3, 5, 3, t.cursor);
        }
        for (unsigned i = 0; i < 2; ++i) {
            SessionTrendView::time(i ? g->endUs() : g->startUs(), true, text, sizeof text);
            label(layer, text, i ? Right - 86 : Left, 173, 87, t.muted, 12, i ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT);
        }
        if (cursor) {
            SessionTrendView::time(f.cursorTime, true, text, sizeof text);
            label(layer, text, 119, 173, 82, t.cursor, 12, LV_TEXT_ALIGN_CENTER);
        }
    }
    if (f.phase != Phase::Held && (f.message || !g)) {
        fill(layer, Left + 5, 95, Right - Left - 9, 26, t.panel);
        label(layer, f.message ? TextRef(f.message) : TextRef(T::Ready), Left + 10, 108, Right - Left - 19,
              t.foreground, 14, LV_TEXT_ALIGN_CENTER);
    }
}
void RecorderView::footer(lv_layer_t *layer) const {
    const auto &f = frame_;
    const Theme &t = *theme_;
    const bool held = f.phase == Phase::Held, rec = f.phase == Phase::Recording;
    const bool busy = f.phase == Phase::Loading || f.phase == Phase::Saving;
    const auto color = traceColor(t, f);
    if (!f.browsing()) {
        if (held && f.message) label(layer, f.message, 6, 192, 119, Recording);
        else label(layer, *f.file ? f.file : "MENU    CSV", 6, 192, 119, t.muted);
    }
    const bool live = !f.browsing() && (f.phase == Phase::Ready || rec);
    if (held || live) {
        if (held) {
            char text[24];
            std::snprintf(text, sizeof text, "x%u", f.zoom);
            label(layer, text, 126, 192, 58, t.accent);
        }
        // The cursor's keys: the arrows on a graph that stands still, HOLD to make a live one stand still.
        label(layer, T::CardCursor, 187, 192, 87, t.muted, 12, LV_TEXT_ALIGN_RIGHT);
        label(layer, held || f.frozen ? "<  >" : "HOLD", 279, 192, 35, t.foreground, 12, LV_TEXT_ALIGN_CENTER);
    } else if (!f.browsing() && f.phase != Phase::SourceHeld) label(layer, f.phase == Phase::Loading ? TextRef("CSV") : busy ? TextRef(T::LogSaving) : TextRef(T::Ready),
                 148, 192, 164, t.muted, 12, LV_TEXT_ALIGN_RIGHT);
    const auto card = [&](int i, TextRef top, TextRef bottom, bool enabled, bool primary = false) {
        const int x = 1 + 80 * i;
        fill(layer, x, 206, 78, 33, t.panel);
        if (primary) fill(layer, x, 206, 78, 2, color);
        label(layer, top, x + 3, 215, 72, enabled ? t.foreground : t.muted, 12, LV_TEXT_ALIGN_CENTER);
        label(layer, bottom, x + 3, 230, 72, enabled ? color : t.muted, 12, LV_TEXT_ALIGN_CENTER);
    };
    if (f.browsing()) {
        if (f.browser == Browser::Clearing) {
            card(3, T::MsgStop, "", true, true);
            return;
        }
        if (f.browser != Browser::List) {
            card(0, T::MsgDelete, f.browser == Browser::DeleteAll ? TextRef(T::MsgAll) : TextRef(""), true);
            card(3, T::Cancel, "", true, true);
            return;
        }
        card(0, T::MsgOpen, "MENU", f.count, f.count);
        card(1, T::MsgDelete, T::MsgAll, f.count);
        card(2, T::MsgDelete, "", f.count);
    } else if (held || f.phase == Phase::Failed) {
        card(0, T::MsgZoom, "-", f.zoom > 1);
        card(1, T::MsgZoom, "+", held);
        card(2, T::JunctionLive, "HOLD", true, true);
    } else {
        const bool ready = f.phase == Phase::Ready;
        card(0, T::TriggerSource, f.input, ready);
        card(1, T::Field, f.field, ready && !f.meter);
        // F3 runs the session: held for KeyGestures::HoldMs it starts a file, tapped it stops one.
        card(2, rec ? T::MsgStop : T::MsgRun, rec ? "F3" : "F3  1 s", ready || rec, ready || rec);
    }
    card(3, T::Back, f.browsing() ? "LIVE" : f.returnToMeter ? "DMM" : "Scope", true, f.phase == Phase::SourceHeld);
}
} // namespace openosc::ui
