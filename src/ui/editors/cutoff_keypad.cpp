#include "openosc/ui/editors/cutoff_keypad.hpp"
#include "openosc/data/decimal.hpp"
#include "openosc/platform/input.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace openosc::ui {
namespace {
constexpr double Scale[] = {1, 1e3, 1e6};
}
void CutoffKeypad::begin(double hz) {
    if (!(hz > 0)) hz = 1000;
    // Four significant digits in whole hundredths of a hertz: the firmware's printf has no floating point.
    // The unit follows the rounded value, so 999.96 Hz opens as 1 kHz.
    const double hundredths = std::min(hz, MaximumHz) * 100;
    uint32_t step = 1;
    while (hundredths / step >= 9999.5) step *= 10;
    const uint64_t rounded = uint64_t(hundredths / step + 0.5) * step;
    unit_ = rounded >= 100000000 ? Unit::MHz : rounded >= 100000 ? Unit::KHz : Unit::Hz;
    length_ = uint8_t(Decimal::fraction(rounded, uint32_t(Scale[unsigned(unit_)]) * 100, text_, sizeof text_));
    row_ = 2; column_ = 0; // On 1.
    fresh_ = true;
}
CutoffKeypad::Key CutoffKeypad::key(unsigned row, unsigned column) {
    static constexpr Key keys[Rows][Columns] = {{Digit7, Digit8, Digit9, UnitHz},
                                                {Digit4, Digit5, Digit6, UnitKHz},
                                                {Digit1, Digit2, Digit3, UnitMHz},
                                                {Digit0, Point, Delete, Enter}};
    return keys[row % Rows][column % Columns];
}
const char *CutoffKeypad::unitName(Unit unit) {
    static constexpr const char *names[] = {"Hz", "kHz", "MHz"};
    return names[unsigned(unit) % 3];
}
const char *CutoffKeypad::label(Key key) {
    static constexpr const char *digits[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
    if (key <= Digit9) return digits[key];
    switch (key) {
    case Point: return ".";
    case Delete: return "<-";
    case UnitHz: return unitName(Unit::Hz);
    case UnitKHz: return unitName(Unit::KHz);
    case UnitMHz: return unitName(Unit::MHz);
    default: return "";
    }
}
double CutoffKeypad::hz() const {
    if (!length_ || (length_ == 1 && text_[0] == '.')) return 0;
    return std::strtod(text_, nullptr) * Scale[unsigned(unit_)];
}
CutoffKeypad::Outcome CutoffKeypad::press(Key key) {
    if (key <= Digit9 || key == Point) {
        if (fresh_) { length_ = 0; text_[0] = 0; fresh_ = false; }
        const bool point = key == Point;
        if (point && std::strchr(text_, '.')) return Outcome::None;
        if (!point && length_ == 1 && text_[0] == '0') length_ = 0; // No leading zero: "05" is "5".
        if (length_ >= Capacity) return Outcome::None;
        if (point && !length_) text_[length_++] = '0';
        text_[length_++] = point ? '.' : char('0' + key);
        text_[length_] = 0;
        return Outcome::Changed;
    }
    switch (key) {
    case Delete:
        fresh_ = false;
        if (!length_) return Outcome::None;
        text_[--length_] = 0;
        return Outcome::Changed;
    case UnitHz: case UnitKHz: case UnitMHz: {
        const Unit unit = Unit(key - UnitHz);
        if (unit == unit_) return Outcome::None;
        unit_ = unit;
        return Outcome::Changed;
    }
    case Enter: return valid() ? Outcome::Done : Outcome::Invalid;
    default: return Outcome::None;
    }
}
CutoffKeypad::Outcome CutoffKeypad::nextUnit() {
    unit_ = Unit((unsigned(unit_) + 1) % 3);
    return Outcome::Changed;
}
CutoffKeypad::Outcome CutoffKeypad::keys(uint32_t keys) {
    if (keys & Keypad::F4) return Outcome::Back;
    if (keys & Keypad::F1) return nextUnit();
    if (keys & Keypad::F2) return press(Delete);
    if (keys & Keypad::F3) return press(Enter);
    if (keys & Keypad::Menu) return press(key(row_, column_));
    if (keys & Keypad::Up) row_ = uint8_t((row_ + Rows - 1) % Rows);
    else if (keys & Keypad::Down) row_ = uint8_t((row_ + 1) % Rows);
    else if (keys & Keypad::Left) column_ = uint8_t((column_ + Columns - 1) % Columns);
    else if (keys & Keypad::Right) column_ = uint8_t((column_ + 1) % Columns);
    else return Outcome::None;
    return Outcome::Changed;
}
} // namespace openosc::ui
