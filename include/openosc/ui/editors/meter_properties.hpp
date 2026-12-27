#pragma once
#include "openosc/settings/meter_f4.hpp"
#include "openosc/board/current.hpp"
#include "openosc/ui/editors/property_list.hpp"
#include "openosc/measurement/dmm/current_loop.hpp"
#include "openosc/measurement/dmm/dbm_reference.hpp"
#include "openosc/measurement/dmm/hold.hpp"
#include "openosc/measurement/dmm/result.hpp"
#include "openosc/measurement/dmm/temperature.hpp"
#include "openosc/ui/format/meter.hpp"
#include "openosc/settings/theme.hpp"
#include <optional>

namespace openosc::ui {
class MeterProperties final : public PropertyList {
public:
    // The DMM's fields in one flat list, the numbering SYST:DMM:CONT and the controller bind to; the
    // menu shows them in groups (MeterMenu). Hold: its own list (MeterHoldProperties), the mode as its
    // value. VoltageWarning: its own list (MeterVoltageWarningProperties), On/Off as its value.
    // CurrentLoop: its own list (MeterCurrentLoopProperties), its span summary as its value.
    // ReadingSize and the function key settings are preferences also reached from Settings.
    // DiodeTones (GitHub #49) and SerialOutput are the board's own rows, last: shown only where the
    // board has them (both on a ZT703S, Diode tones alone on a ZT706S).
    enum Row { Range, Display, Colors, Digits, Appearance, Layout, Statistics, BarGraph, BarUnit, Relative, Hold, VoltageWarning,
               CurrentLoop, ResetStatistics, Logging, SessionLog, TemperatureSensor, ThermocoupleType, JunctionSource, ColdJunction,
               LeadResistance, TemperatureOffset, TemperatureUnit, ReadingSize, RememberFunction, F2Priority, F4Temperature, F4CurrentLoop, CurrentClamp, DbmReference, DbmCustom,
               DiodeTones, SerialOutput, Count };
    static constexpr auto Features = board::Current::Features;
    static_assert(!Features.dmmSerialOutput || Features.diodeTones, "the shown rows are a prefix of Row");
    static constexpr unsigned VisibleRows = Features.dmmSerialOutput ? Count : Features.diodeTones ? SerialOutput : DiodeTones;
    explicit MeterProperties(const dmm::Result &result, unsigned display = 0, bool statistics = true,
                             bool relative = false, bool logging = false, bool serial=false, bool jackBusy=false,
                             unsigned face = 0, unsigned palette = 0, const Theme *theme = nullptr,
                             dmm::HoldMode hold = dmm::HoldMode::Manual)
        : result_(result), display_(display), face_(face), palette_(palette), statistics_(statistics), relative_(relative),
          logging_(logging),serial_(serial),jackBusy_(jackBusy), theme_(theme), hold_(hold) {}
    unsigned display() const { return display_; }
    unsigned face() const { return face_; }
    unsigned palette() const { return palette_; }
    bool statistics() const { return statistics_; }
    bool barGraph() const { return bar_; }
    MeterProperties &barGraph(bool shown) { bar_ = shown; return *this; }
    bool barUnit() const { return barUnit_; } // The unit after the bar scale's last number.
    MeterProperties &barUnit(bool shown) { barUnit_ = shown; return *this; }
    bool relative() const { return relative_; }
    bool automatic() const { return result_.range == dmm::RangeMode::Auto; }
    bool logging() const { return logging_; }
    // Session log's value: REC; Logging's: REC and how long the session has run.
    MeterProperties &session(bool recording, uint32_t elapsedS = 0) { session_ = recording; elapsedS_ = elapsedS; return *this; }
    bool session() const { return session_; }
    uint32_t sessionElapsed() const { return elapsedS_; }
    bool readingLarge() const { return large_; } // Reading digits size: Large.
    MeterProperties &readingLarge(bool large) { large_ = large; return *this; }
    bool rememberFunction() const { return remember_; }
    MeterProperties &rememberFunction(bool enabled) { remember_ = enabled; return *this; }
    MeterF4 f4() const { return f4_; }
    MeterProperties &f4(MeterF4 options) { f4_ = options; return *this; }
    unsigned f2Priority() const { return f2Priority_; } // MeterPreferences::f2Priority.
    MeterProperties &f2Priority(unsigned priority) { f2Priority_ = uint8_t(priority); return *this; }
    MeterProperties &voltageWarning(bool enabled) { warning_ = enabled; return *this; } // Voltage warning's value.
    bool qc() const { return qc_; }
    MeterProperties &qc(bool enabled) { qc_ = enabled; return *this; } // QC check's value (MeterMenu::QcCheck).

    MeterProperties &currentLoop(const dmm::CurrentLoopSettings &settings) { currentLoop_ = settings; return *this; }
    dmm::CurrentClamp::Scale clamp() const { return clamp_; }
    MeterProperties &clamp(dmm::CurrentClamp::Scale scale) { clamp_ = scale; return *this; }
    dmm::DbmReference dbm() const { return dbm_; }
    MeterProperties &dbm(dmm::DbmReference reference) { dbm_ = reference; return *this; }
    bool diodeTones() const { return diodeTones_; }
    MeterProperties &diodeTones(bool enabled) { diodeTones_ = enabled; return *this; }
    // Diode tones on, but no Wireless Module buzzer to play them: its value says so.
    MeterProperties &tonesSilent(bool silent) { tonesSilent_ = silent; return *this; }
    bool serial() const { return serial_; }
    dmm::TemperatureSettings temperature() const { return temperature_; }
    MeterProperties &temperature(dmm::TemperatureSettings settings) {
        temperature_ = settings;
        readingOffsetDeciC_ = settings.offsetDeciC;
        return *this;
    }
    static constexpr size_t TemperatureLineBytes = 48;
    // The line over the Temperature rows (GitHub #608): the reading in the unit chosen here, with the offset being
    // edited in place of its own; the function's name alone without an absolute temperature.
    void temperatureLine(char *output, size_t capacity) const;
    // A newer reading for that line, `status` the DMM's (Session::status), with the offset already in it. The rows and
    // an edit under way stay. True: the line reads differently.
    bool reading(const dmm::Result &result, DataStatus status, int8_t offsetDeciC);
    MeterProperties &mcuJunction(std::optional<int16_t> reading) { mcuJunction_ = reading; return *this; }
    const char *notice() const override { return MeterText::function(result_); }
    const char *title() const override { return tr(TextId::MeasurementTitle); }
    unsigned count() const override { return VisibleRows; }
    PropertyKind kind(unsigned row) const override;
    TextId nameId(unsigned row) const override;
    void value(unsigned row, char *output, size_t capacity) const override;
    unsigned options(unsigned row) const override;
    unsigned option(unsigned row) const override;
    void optionName(unsigned row, unsigned index, char *output, size_t capacity) const override;
    bool choose(unsigned row, unsigned index) override;
    void adjust(unsigned row, int step) override;
    int coarseStep(unsigned row) const override { return row == DbmCustom && dbm_.custom >= 1000 ? 100 : 10; }
    int32_t number(unsigned row) const override;
    void setNumber(unsigned row, int32_t value) override;
    void beginEdit(unsigned row) override;
    // Base colors: each palette's body as its sample (as Appearance > Base colors); needs the theme
    // in force (a stable one: the owner's), without it no sample.
    bool optionSwatch(unsigned row, unsigned index, uint32_t &rgb) const override;
    bool valueSwatch(unsigned row, uint32_t &rgb) const override { return optionSwatch(row, palette_, rgb); }
private:
    void windowNote(char *output, size_t capacity) const;
    bool ranged() const; // The function shown has ranges (dmm::Ranges::selectable): else Range is Info, "None".
    dmm::Result result_;
    unsigned display_, face_, palette_;
    bool statistics_, relative_, logging_,serial_,jackBusy_, bar_ = true, barUnit_ = true, session_ = false, warning_ = true, diodeTones_ = false, qc_ = false;
    bool large_ = true, remember_ = false, tonesSilent_ = false;
    uint8_t f2Priority_ = 0;
    int8_t readingOffsetDeciC_ = 0; // The offset result_ includes; temperature_ may hold another, being edited.
    dmm::CurrentClamp::Scale clamp_ = dmm::CurrentClamp::Off;
    dmm::DbmReference dbm_;
    MeterF4 f4_;
    uint32_t elapsedS_ = 0;
    const Theme *theme_;
    dmm::HoldMode hold_;
    dmm::CurrentLoopSettings currentLoop_;
    dmm::TemperatureSettings temperature_;
    std::optional<int16_t> mcuJunction_;
};
} // namespace openosc::ui
