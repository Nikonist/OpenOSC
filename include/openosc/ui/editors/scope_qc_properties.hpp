#pragma once
#include "openosc/ui/editors/property_list.hpp"
#include "openosc/ui/scope/mask_test.hpp"

namespace openosc::ui {
// Analyze > QC check (docs/SCOPE_QC_CHECK.md): the scope's mask test. The check on or off, the channel,
// where its reference comes from (the channel now, the REF trace, a saved CSV), the band (in divisions,
// percent or volts and time, up/down and left/right), what a FAIL does (stop, save the capture,
// log), the red marks, the counts and their reset. The draft is the controller's (ScopeQcSettings).
class ScopeQcProperties final : public PropertyList {
public:
    enum class Row : uint8_t { Active, Channel, Reference, File, Tolerance, Vertical, Horizontal, Every, NoSignal, StopAfter, Stop, Save,
                               SaveWorst, SaveMost, SaveGap, Log, LogPasses, Highlight, Results, Reset, Again, Count };
    // `file`: the chosen CSV's name ("" none).
    ScopeQcProperties(const plot::ScopeQcSettings &settings = {}, bool active = false, const char *file = "")
        : settings_(settings), active_(active), file_(file ? file : "") {}
    ScopeQcProperties &counts(uint32_t passes, uint32_t fails, uint32_t saved, uint32_t noSignals = 0) {
        passes_ = passes; fails_ = fails; saved_ = saved; noSignals_ = noSignals; return *this;
    }
    // Volts and time step as the V/div keys do (Settings > V/div steps): 1-2-5, or All.
    ScopeQcProperties &allSteps(bool all) { allSteps_ = all; return *this; }
    const char *title() const override;
    unsigned count() const override;
    Row row(unsigned index) const;
    unsigned index(Row row) const; // count() when not shown.
    bool separatorAbove(unsigned index) const override;
    PropertyKind kind(unsigned index) const override;
    TextId nameId(unsigned index) const override;
    void value(unsigned index, char *output, size_t capacity) const override;
    unsigned options(unsigned index) const override;
    unsigned option(unsigned index) const override;
    void optionName(unsigned index, unsigned option, char *output, size_t capacity) const override;
    bool choose(unsigned index, unsigned option) override;
    void adjust(unsigned index, int direction) override;
    int32_t number(unsigned index) const override;
    void setNumber(unsigned index, int32_t value) override;
    const plot::ScopeQcSettings &settings() const { return settings_; }
    bool active() const { return active_; }

private:
    bool values() const { return settings_.tolerance == plot::ScopeQcSettings::Tolerance::Values; }
    plot::ScopeQcSettings settings_;
    bool active_ = false, allSteps_ = false;
    const char *file_ = "";
    uint32_t passes_ = 0, fails_ = 0, saved_ = 0, noSignals_ = 0;
};
} // namespace openosc::ui
