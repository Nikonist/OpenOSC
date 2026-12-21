// Analyze > Waveform clone (docs/WAVEFORM_CLONE.md): a part of the record on show made into the generator's
// Arbitrary waveform (scope::WaveformClone), previewed in the panel, sent to the generator at the rate that
// plays it at its captured speed, and saved as a CSV in /openosc/AWG (then also restored at startup when it is
// the one loaded). The panel's draft is on the LVGL heap while the panel is open (serviceClone frees it).
#include "openosc/application/controller.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/storage/directories.hpp"
#include "openosc/storage/layout.hpp"
#include "openosc/ui/scope/format.hpp"
#include "lvgl.h"
#include <cmath>
#include <cstdio>
#include <new>
#include <type_traits>

namespace openosc {
struct ApplicationController::CloneWorkspace {
    ui::CloneDraft draft;
    ui::WaveformCloneProperties list{&draft};
    uint32_t sentRevision = 0;   // The generator's table revision once this panel's waveform went to it.
#if OPENOSC_BOARD == 703
    generator::ArbitraryBanks::Table *scratch = nullptr; // A third bank while a built shape plays (as the AWG loader).
#endif
};
void ApplicationController::openClone(uint32_t now) {
    if (!clone_) {
        void *memory = lv_malloc(sizeof(CloneWorkspace));
        if (!memory) { view_.notify(Tooltip::Critical, tr(TextId::MsgNotLoadedWaveformMemoryOrRateUnavailable), now); return; }
        clone_ = new (memory) CloneWorkspace;
        clone_->draft.request.channel = uint8_t(selectedChannel_ & 1);
    }
    computeClone();
    openPanel(Panel::Clone, clone_->list, ui::WaveformCloneProperties::Part);
}
void ApplicationController::closeClone() {
    if (!clone_) return;
    data_.generator().abortArbitrary(clone_);
#if OPENOSC_BOARD == 703
    if (clone_->scratch) lv_free(clone_->scratch);
#endif
    clone_->~CloneWorkspace();
    lv_free(clone_);
    clone_ = nullptr;
}
void ApplicationController::serviceClone() {
    if (clone_ && panel_ != Panel::Clone) closeClone(); // Back, MODE, a remote menu, any other path.
}
// The record on show (else the newest), the part the settings choose, the generator's limits at its clock.
void ApplicationController::computeClone() {
    auto &d = clone_->draft;
    const auto &widget = view_.waveform();
    const auto &model = widget.model();
    const auto &options = widget.options();
    const auto &v = model.viewport();
    d.cursors = options.cursors.time && (options.mode == plot::Mode::Time || options.mode == plot::Mode::SpectrumOverlay);
    if (!d.cursors && d.request.section == scope::CloneRequest::Section::Cursors) d.request.section = scope::CloneRequest::Section::Screen;
    for (unsigned c = 0; c < 2; ++c) d.channelNumber[c] = uint8_t(view_.channelView().number(c));
    const double first = double(v.startQ16) / 65536, span = double(v.spanQ16) / 65536;
    if (d.request.section == scope::CloneRequest::Section::Cursors) {
        d.request.first = first + span * options.cursors.xA / 1000;
        d.request.last = first + span * options.cursors.xB / 1000;
    } else { d.request.first = first; d.request.last = first + span; }
    using Limits = generator::ArbitraryLimits;
    d.request.minimumPoints = Limits::MinimumPoints;
    d.request.maximumPoints = Limits::MaximumPoints;
    d.request.maximumRate = Limits::maximumSamplesPerSecond(data_.generator().snapshot().timerHz);
    scope::FrameLease lease;
    const bool held = model.hasFrame() && (data_.acquireShownScope(lease, model.metadata()) || data_.acquireScopeWait(lease));
    d.result = held && v.spanQ16 ? scope::WaveformClone::make(lease.view(), d.request, d.codes) : scope::CloneResult{};
    if (!held && model.hasFrame() && model.metadata().rolling) d.result.status = scope::CloneResult::Status::Rolling;
    ++d.revision;
    d.preview = data_.generator().settings();
    d.preview.shape = generator::Shape::Arbitrary;
    if (d.result.ok()) d.preview.arbitrarySamplesPerSecond = d.result.rate;
}
void ApplicationController::cloneKeys(uint32_t keys, uint32_t now) {
    if (!keys || !clone_) return;
    auto &list = clone_->list;
    const auto key = fieldKeys(keys, list, now);
    if (key == FieldKey::Closed) return; // Back: Analyze on its row (scopeMenuBack); serviceClone frees the draft.
    if (key == FieldKey::Committed) computeClone();
    if (key == FieldKey::Action) {
        if (navigator_.row() == ui::WaveformCloneProperties::Send) sendClone(now);
        else if (navigator_.row() == ui::WaveformCloneProperties::Save) saveClone(now);
        else if (navigator_.row() == ui::WaveformCloneProperties::Refresh) computeClone();
    }
    if (clone_ && panel_ == Panel::Clone) view_.properties(list, navigator_);
}
// What the preview shows (the record as the panel was opened or last changed) into the generator's stage, then its waveform at the captured speed (Arbitrary selected; the output
// stays on or off as it was). Volatile, as an SCPI upload: Save as AWG file keeps it for the next start.
void ApplicationController::sendClone(uint32_t now) {
    const auto &r = clone_->draft.result;
    char text[160];
    if (!r.ok()) {
        ui::WaveformCloneProperties::describe(r, clone_->draft.channelNumber[clone_->draft.request.channel & 1], text, sizeof text);
        view_.notify(Tooltip::Unavailable, text, now);
        return;
    }
    if (bodeOwns() || data_.zeroBusy()) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgNotLoadedWaveformMemoryOrRateUnavailable), now); return; }
    auto &output = data_.generator();
    using Stage = generator::ArbitraryBanks::Stage;
    auto stage = output.beginArbitrary(clone_);
#if OPENOSC_BOARD == 703
    if (stage == Stage::Conflict) { // A built-in DAC signal plays and a waveform is loaded: lend a third bank.
        if (!clone_->scratch) clone_->scratch = static_cast<generator::ArbitraryBanks::Table *>(lv_malloc(sizeof(generator::ArbitraryBanks::Table)));
        if (clone_->scratch) stage = output.beginArbitrary(clone_, clone_->scratch);
    }
#endif
    switch (stage) {
    case Stage::Ready: break;
    case Stage::Busy: view_.notify(Tooltip::Unavailable, tr(TextId::MsgAwgMemoryInUseOverUsb), now); return;
    case Stage::Conflict: view_.notify(Tooltip::Unavailable, tr(TextId::MsgTurnTheOutputOffOrSelectAwg), now); return;
    default: view_.notify(Tooltip::Unavailable, tr(TextId::MsgNoAwgOnThisGenerator), now); return;
    }
    const unsigned points = r.points;
    const uint32_t rate = r.rate;
    bool staged = true;
    for (unsigned k = 0; k < points && staged; ++k) staged = output.putArbitrary(clone_, k, clone_->draft.codes[k]);
    if (!staged || !commitArbitrary(clone_, points, generator::ArbitrarySource::Remote, now, rate)) {
        output.abortArbitrary(clone_);
        view_.notify(Tooltip::Critical, tr(TextId::MsgNotLoadedWaveformMemoryOrRateUnavailable), now);
        return;
    }
    clone_->sentRevision = output.snapshot().arbitraryRevision;
    char count[12], frequency[24];
    std::snprintf(count, sizeof count, "%u", points);
    plot::Format::quantity(double(rate) / points, "Hz", frequency, sizeof frequency, 4);
    if (output.enabled()) i18n::format<TextId::CloneSent>(text, sizeof text, count, frequency);
    else i18n::format<TextId::CloneSentOff>(text, sizeof text, count, frequency);
    view_.notify(Tooltip::Done, text, now);
}
// CLONEnnn_<rate>Sps.csv in /openosc/AWG, in the AWG loader's format (its name suggests the rate when loaded);
// the waveform just sent from this panel is then the generator's file, restored at the next start.
void ApplicationController::saveClone(uint32_t now) {
    auto &d = clone_->draft;
    char text[160];
    if (!d.result.ok()) {
        ui::WaveformCloneProperties::describe(d.result, d.channelNumber[d.request.channel & 1], text, sizeof text);
        view_.notify(Tooltip::Unavailable, text, now);
        return;
    }
    if (!fs_.mounted() || fs_.readOnly() || storage::ensureDirectory(storage::Layout::Awg) != FR_OK) {
        view_.notify(Tooltip::Critical, tr(TextId::CloneSaveFailed), now);
        return;
    }
    char name[generator::AwgFilename::Capacity], path[96];
    bool named = false;
    for (unsigned id = 1; id <= 999 && !named; ++id) {
        std::snprintf(name, sizeof name, "CLONE%03u_%luSps.csv", id, static_cast<unsigned long>(d.result.rate));
        std::snprintf(path, sizeof path, "%s/%s", storage::Layout::Awg, name);
        FILINFO info{};
        named = f_stat(path, &info) == FR_NO_FILE;
    }
    auto *file = named ? static_cast<FIL *>(lv_malloc(sizeof(FIL))) : nullptr;
    bool ok = file && f_open(file, path, FA_WRITE | FA_CREATE_NEW) == FR_OK;
    if (ok) {
        char chunk[512];
        size_t used = size_t(std::snprintf(chunk, sizeof chunk, "# OpenOSC waveform clone: %u points at %lu S/s\r\ncode\r\n", d.result.points,
                                           static_cast<unsigned long>(d.result.rate)));
        for (unsigned k = 0; ok && k <= d.result.points; ++k) {
            if (k == d.result.points || used > sizeof chunk - 8) {
                UINT written = 0;
                ok = f_write(file, chunk, UINT(used), &written) == FR_OK && written == used;
                used = 0;
            }
            if (k < d.result.points) used += size_t(std::snprintf(chunk + used, sizeof chunk - used, "%u\r\n", unsigned(d.codes[k])));
        }
        ok = f_close(file) == FR_OK && ok;
        if (!ok) f_unlink(path);
    }
    if (file) lv_free(file);
    if (!ok) { view_.notify(Tooltip::Critical, tr(TextId::CloneSaveFailed), now); return; }
    const auto snapshot = data_.generator().snapshot();
    if (clone_->sentRevision && snapshot.arbitraryRevision == clone_->sentRevision) { // The generator plays this file now.
        preferences_.awgFile(name);
        changed(now);
    }
    i18n::format<TextId::CloneSaved>(text, sizeof text, name);
    view_.notify(Tooltip::Done, text, now);
}
} // namespace openosc
