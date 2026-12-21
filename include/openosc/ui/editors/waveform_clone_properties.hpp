#pragma once
#include "openosc/acquisition/waveform_clone.hpp"
#include "openosc/generator/waveform.hpp"
#include "openosc/ui/editors/property_list.hpp"

namespace openosc::ui {
// Analyze > Waveform clone (docs/WAVEFORM_CLONE.md): what to cut from the record on show and how, the waveform
// that makes (its preview, its points and how often it repeats, or why there is none), then Send to generator,
// Save as AWG file and Take the newest record (in RUN the waveform stays the one previewed until then). The draft lives with the panel (the controller's, on the LVGL heap while it is open).
struct CloneDraft {
    scope::CloneRequest request;
    scope::CloneResult result;
    uint16_t codes[generator::ArbitraryLimits::MaximumPoints]{};
    uint32_t revision = 0;     // A new waveform each time the codes change (the preview redraws).
    bool cursors = false;      // The time cursors are on: Between cursors can be chosen.
    uint8_t channelNumber[2] = {1, 2}; // How the channels are named on screen (Swap CH1/CH2).
    generator::Settings preview;
};
class WaveformCloneProperties final : public PropertyList {
public:
    enum Row : unsigned { Result, Source, Part, Level, Invert, Send, Save, Refresh, Count }; // The result first: always in view.
    explicit WaveformCloneProperties(CloneDraft *draft = nullptr) : draft_(draft) {}
    const char *title() const override { return tr(TextId::AnalyzeWaveformClone); }
    const char *notice() const override { return notice_; }
    const generator::Settings *preview() const override { return draft_ ? &draft_->preview : nullptr; }
    const uint16_t *previewSamples(unsigned &points, uint32_t &revision) const override;
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned row) const override;
    TextId nameId(unsigned row) const override;
    void name(unsigned row, char *output, size_t capacity) const override;
    void value(unsigned row, char *output, size_t capacity) const override;
    unsigned options(unsigned row) const override;
    unsigned option(unsigned row) const override;
    void optionName(unsigned row, unsigned index, char *output, size_t capacity) const override;
    bool choose(unsigned row, unsigned index) override;
    static void describe(const scope::CloneResult &result, unsigned channelNumber, char *output, size_t capacity); // The result row.
private:
    CloneDraft *draft_;
    const char *notice_ = nullptr;
};
} // namespace openosc::ui
