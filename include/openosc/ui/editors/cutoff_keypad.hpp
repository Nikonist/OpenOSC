#pragma once
#include <cstddef>
#include <cstdint>

namespace openosc::ui {
// Channel > Filter > Cutoff: an on-screen keypad for a frequency of 10 Hz .. 50 MHz. Four rows of keys
//   7 8 9 Hz / 4 5 6 kHz / 1 2 3 MHz / 0 . <- Enter
// the arrows move the frame, MENU presses the framed key. Under the screen: F1 cycles the unit (Hz, kHz,
// MHz), F2 deletes the last character, F3 is Enter (takes the frequency and closes the keypad), F4 goes back.
// A unit key chooses the unit of the number typed; Enter takes number x unit when it is in range. The
// keypad opens on the cutoff in force, which the first digit typed replaces.
class CutoffKeypad {
public:
    enum class Unit : uint8_t { Hz, KHz, MHz };
    enum class Outcome : uint8_t { None, Changed, Done, Back, Invalid };
    enum Key : uint8_t { Digit0, Digit1, Digit2, Digit3, Digit4, Digit5, Digit6, Digit7, Digit8, Digit9, Point, Delete,
                         UnitHz, UnitKHz, UnitMHz, Enter };
    static constexpr unsigned Rows = 4, Columns = 4, Capacity = 8;
    static constexpr double MinimumHz = 10, MaximumHz = 50e6;

    void begin(double hz);
    Outcome keys(uint32_t keys);
    Outcome press(Key key);
    const char *text() const { return text_; }
    Unit unit() const { return unit_; }
    static const char *unitName(Unit unit);
    Outcome nextUnit(); // F1: Hz, kHz, MHz, then Hz again.
    unsigned row() const { return row_; }
    unsigned column() const { return column_; }
    static Key key(unsigned row, unsigned column);
    static const char *label(Key key); // Enter's: none (the view names it in the language in force).
    double hz() const;                 // 0 without a number.
    bool valid() const { const double f = hz(); return f >= MinimumHz * 0.99995 && f <= MaximumHz * 1.00005; }

private:
    char text_[Capacity + 1]{};
    uint8_t length_ = 0, row_ = 2, column_ = 0;
    Unit unit_ = Unit::Hz;
    bool fresh_ = true; // The cutoff in force, shown until the first digit or point.
};
} // namespace openosc::ui
