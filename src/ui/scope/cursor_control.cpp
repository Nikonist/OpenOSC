#include "openosc/ui/scope/cursor_control.hpp"
#include "openosc/i18n/text.hpp"
#include <algorithm>

namespace openosc::plot {
namespace {
bool timeLine(CursorLine line) { return line == CursorLine::TimeA || line == CursorLine::TimeB; }
bool levelLine(CursorLine line) { return line == CursorLine::LevelA || line == CursorLine::LevelB; }
bool pairLine(CursorLine line) { return line == CursorLine::PairA || line == CursorLine::PairB; }
// Only visible lines can receive focus. In paired mode the two pairs take their place.
bool shown(CursorLine line, const CursorOptions &c) {
    if (CursorControl::pairs(c)) return pairLine(line);
    return timeLine(line) ? c.time : levelLine(line) && c.voltage;
}
bool sideB(CursorLine line) {
    return line == CursorLine::TimeB || line == CursorLine::LevelB || line == CursorLine::PairB;
}
void step(uint16_t &permille, int pixels, unsigned span) {
    if (!span || !pixels) return;
    const int pixel = cursorPixel(permille, int(span)) + pixels;
    permille = uint16_t(std::clamp<int>((pixel * 2000 + int(span)) / int(2 * span), 0, 1000));
}
} // namespace
bool CursorControl::available(const Options &options) {
    return options.mode != Mode::XY && options.mode != Mode::Waterfall && options.mode != Mode::Eye && options.mode != Mode::Map && (options.cursors.time || options.cursors.voltage);
}
void CursorControl::cycleMode(CursorOptions &c, int direction) {
    const int mode = (int(c.time) | int(c.voltage) << 1) + (direction < 0 ? -1 : 1);
    c.time = mode & 1; c.voltage = mode & 2;
}
const char *CursorControl::lineName(CursorLine line, bool spectrum) {
    switch (line) {
    case CursorLine::TimeA: return tr(spectrum ? TextId::CursorFrequencyA : TextId::CursorTimeA);
    case CursorLine::TimeB: return tr(spectrum ? TextId::CursorFrequencyB : TextId::CursorTimeB);
    case CursorLine::LevelA: return tr(TextId::CursorLevelA);
    case CursorLine::LevelB: return tr(TextId::CursorLevelB);
    case CursorLine::PairA: return "A";
    case CursorLine::PairB: return "B";
    default: return "";
    }
}
bool CursorControl::moves(CursorLine focus, CursorLine line) {
    if (focus == line) return line != CursorLine::None;
    if (!pairLine(focus) || !(timeLine(line) || levelLine(line))) return false;
    return sideB(focus) == sideB(line);
}
CursorLine CursorControl::first(const CursorOptions &c) {
    if (pairs(c)) return CursorLine::PairA;
    return c.time ? CursorLine::TimeA : c.voltage ? CursorLine::LevelA : CursorLine::None;
}
CursorLine CursorControl::following(CursorLine line, const CursorOptions &c) {
    if (pairs(c)) return line == CursorLine::PairA ? CursorLine::PairB : CursorLine::PairA;
    if (line == CursorLine::None || pairLine(line)) return first(c);
    for (unsigned i = 0; i < 4; ++i) {
        line = line == CursorLine::LevelB ? CursorLine::TimeA : CursorLine(unsigned(line) + 1);
        if (shown(line, c)) return line;
    }
    return CursorLine::None;
}
void CursorControl::enter(const CursorOptions &c) { line_ = first(c); }
void CursorControl::sync(const CursorOptions &c) {
    if (shown(line_, c)) return;
    const bool b = sideB(line_);
    // Keep A or B when switching modes. Prefer the time line when leaving a pair.
    if (line_ != CursorLine::None && pairs(c)) line_ = b ? CursorLine::PairB : CursorLine::PairA;
    else if (pairLine(line_) && c.time) line_ = b ? CursorLine::TimeB : CursorLine::TimeA;
    else if (pairLine(line_) && c.voltage) line_ = b ? CursorLine::LevelB : CursorLine::LevelA;
    else enter(c);
}
void CursorControl::next(const CursorOptions &c) { line_ = following(line_, c); }
CursorLine CursorControl::move(CursorOptions &c, int horizontal, int vertical, bool fine, unsigned width, unsigned height) const {
    if (width < 2 || height < 2 || !shown(line_, c)) return CursorLine::None;
    const int amount = fine ? 1 : 8;
    const bool b = sideB(line_);
    const auto time = b ? CursorLine::TimeB : CursorLine::TimeA;
    const auto level = b ? CursorLine::LevelB : CursorLine::LevelA;
    auto &x = b ? c.xB : c.xA;
    auto &y = b ? c.yB : c.yA;
    const auto oldX = x, oldY = y;
    if (horizontal && moves(line_, time)) step(x, horizontal * amount, width - 1);
    if (vertical && moves(line_, level)) step(y, vertical * amount, height - 1);
    if (x != oldX) return time;
    if (y != oldY) return level;
    return CursorLine::None;
}
} // namespace openosc::plot
