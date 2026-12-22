#pragma once
#include "openosc/ui/components/elements.hpp"
#include "openosc/power/battery.hpp"
#include "openosc/settings/color_value.hpp"

namespace openosc::ui {
// What a battery picture shows for a state: shared by the status bar's indicator and the Recorder's header.
struct BatteryReadout {
    static constexpr uint32_t Outline = 0x94a3b8, Fill = 0x4ade80, Alert = 0xf87171;
    static constexpr unsigned Bars = 5;
    static bool charging(const power::BatteryState &state) { return state.external && !state.full; }
    // While charging the icon holds a plus in place of its level.
    static unsigned bars(const power::BatteryState &state) { return state.valid && !charging(state) ? state.bars : 0; }
    static const char *symbol(const power::BatteryState &state) { return charging(state) ? "+" : !state.valid ? "?" : ""; }
    // The percentage is a number off the charger, and on it once the cell is full.
    static bool percentKnown(const power::BatteryState &state) { return state.measured && (!charging(state) || state.percent == 100); }
};
class BatteryIndicator {
    static constexpr uint32_t DefaultOutline = BatteryReadout::Outline, DefaultFill = BatteryReadout::Fill, DefaultAlert = BatteryReadout::Alert;
public:
    void clear() { if (root_) lv_obj_delete(root_); }
    void create(lv_obj_t *parent);
    void update(const power::BatteryState &state);
    void display(uint8_t mode, uint8_t color = ColorValue::Inherit); // 0 icon, 1 volts, 2 percent.
    void centerIn(int height) { if (root_) lv_obj_set_y(root_, (height - 14) / 2); }
    void colors(uint32_t outline = DefaultOutline, uint32_t fill = DefaultFill, uint32_t alert = DefaultAlert);
    bool text() const { return mode_ != 0; } // Volts or percent: the wider column (StatusBarLayout::BatteryText).
private:
    void applyMode();
    lv_obj_t *root_=nullptr,*bar_=nullptr,*cap_=nullptr,*symbol_=nullptr,*text_=nullptr;
    power::BatteryState state_;
    uint32_t cached_=0xffffffffU;
    uint8_t mode_ = 0, textColor_ = ColorValue::Inherit;
    uint32_t outline_ = DefaultOutline, fill_ = DefaultFill, alert_ = DefaultAlert;
};
} // namespace openosc::ui
