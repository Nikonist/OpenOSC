#pragma once
#include "openosc/measurement/dmm/qc_check.hpp"
#include "openosc/ui/editors/property_list.hpp"

namespace openosc::ui {
// Measurement > QC check, made by Nikonist (dmm::QcSettings): the parameters of the check, the same rows
// with the check on or off (from a hold of a mode key, F1-F4, one second, or from the DMM menu). Method:
// nominal with a tolerance, or Min and Max. Nominal, Min and Max are taken from the live reading: MENU
// shows it in the field, MENU again keeps it (the controller drives that with capture()). The rows after
// them: the beep (only on a board with tones, Capabilities::diodeTones), Cpk on the DMM screen (kept with
// or without the check), the state and counts of the session, Reset settings and the list of the saved QC
// log files. The log itself is saved when the check is turned off.
class MeterQcProperties final : public PropertyList {
public:
    enum class Row : uint8_t { Method, Nominal, Tolerance, Low, High, Beep, Display, CpkOnScreen, Results, Statistics, Reset, Files, Count };
    explicit MeterQcProperties(const dmm::QcSettings &settings = {}, bool fahrenheit = false,
                               dmm::TemperatureSensor sensor = dmm::TemperatureSensor::Thermocouple)
        : settings_(settings), sensor_(sensor), fahrenheit_(fahrenheit) {}
    const dmm::QcSettings &settings() const { return settings_; }
    MeterQcProperties &counts(uint32_t passes, uint32_t fails) { passes_ = passes; fails_ = fails; return *this; }
    // The field being taken from the live reading (Count: none), with that reading.
    MeterQcProperties &capture(Row row, bool valid = false, double live = 0) { capture_ = row; liveValid_ = valid; live_ = live; return *this; }
    // No Wireless Module buzzer to play the beep now: its row's name says so while it is on.
    MeterQcProperties &tonesSilent(bool silent) { tonesSilent_ = silent; return *this; }
    bool tonesSilent() const { return tonesSilent_; }
    bool capturing() const { return capture_ != Row::Count; }
    // The row the cursor is on (the controller sets it before each draw): the hint shows on Nominal, Min and Max only.
    MeterQcProperties &focus(unsigned index) { focus_ = index; return *this; }
    Row capturing(unsigned index) const { return row(index) == capture_ ? capture_ : Row::Count; }
    Row row(unsigned index) const; // The kind of row shown at `index`.
    unsigned index(Row row) const;
    const char *title() const override;
    const char *notice() const override;
    unsigned count() const override;
    PropertyKind kind(unsigned row) const override;
    TextId nameId(unsigned row) const override;
    void name(unsigned row, char *output, size_t capacity) const override;
    void value(unsigned row, char *output, size_t capacity) const override;
    unsigned options(unsigned row) const override;
    unsigned option(unsigned row) const override;
    void optionName(unsigned row, unsigned index, char *output, size_t capacity) const override;
    bool choose(unsigned row, unsigned index) override;

private:
    bool shown(Row row) const;
    dmm::QcSettings settings_;
    mutable char title_[64]{};
    uint32_t passes_ = 0, fails_ = 0;
    Row capture_ = Row::Count;
    dmm::TemperatureSensor sensor_; // Names a temperature's check.
    unsigned focus_ = 0;
    bool liveValid_ = false, fahrenheit_ = false, tonesSilent_ = false;
    double live_ = 0;
};
} // namespace openosc::ui
