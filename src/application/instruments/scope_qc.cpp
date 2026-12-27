#include "openosc/application/controller.hpp"
#include "openosc/data/decimal.hpp"
#include "openosc/data/gzip_stream.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/data/zlib_arena.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/settings/json_workspace.hpp"
#include "openosc/storage/directories.hpp"
#include "openosc/storage/json_files.hpp"
#include "openosc/platform/input.hpp"
#include "openosc/storage/layout.hpp"
#include "openosc/ui/scope/format.hpp"
#include "openosc/ui/scope/viewport.hpp"
#include "ff.h"
#include "lvgl.h"
#include "zlib.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>
#include <strings.h>

// Analyze > QC check (docs/SCOPE_QC_CHECK.md): the scope's mask test. Turned on, it takes the reference
// (the channel's trace now, the REF trace, or a saved CSV drawn at this view) as the REF trace, builds the
// band around it (plot::MaskTest) and checks every new capture of the channel against it while the plot
// is shown; a FAIL stops, saves the capture or writes the log as chosen. The band, the counts and
// the last failure's columns are drawn over the plot. Its memory (the band, the log's buffer, a file
// being read) is the LVGL heap's while the check is on or its panel open.
namespace openosc {
namespace {
bool timeView(plot::Mode mode) { return mode == plot::Mode::Time || mode == plot::Mode::SpectrumOverlay; }
constexpr const char *SettingsPath = "/openosc/SETTINGS/scope_qc.json";
constexpr size_t SettingsCapacity = JSON_OBJECT_SIZE(24) + 320;
constexpr uint32_t LogFlushMs = 2000;
// A .CSV.GZ reference: zlib's inflate state (7 KiB) and its window share the 16 KiB Trial area
// (ZlibArena), so the window is 8 KiB, not zlib's 32 KiB (which does not fit: only the first slice
// would be read). The meter's own files use a 1 KiB window (GzipStream).
constexpr int InflateWindowBits = 13;
static_assert(GzipStream::WindowBits <= InflateWindowBits, "The meter's own .CSV.GZ files must be readable");
// A reference file: read for this long a main-loop pass (a long record's CSV is megabytes).
constexpr uint32_t LoadSliceMs = 8;
bool endsWith(const char *name, const char *tail) {
    const size_t a = std::strlen(name), b = std::strlen(tail);
    return a > b && !strcasecmp(name + a - b, tail);
}
} // namespace

struct ApplicationController::ScopeQcWorkspace {
    plot::MaskTest mask;
    ui::ScopeQcProperties list;
    plot::MaskGeometry built; // The view the band was built for: another one builds it again.
    char label[96] = "";
    // Check every N s: the next tick (the first new capture from it is checked), the last new capture
    // (No signal: none for too long), no-signal events, the tolerance's rows (the margin's 100 %).
    uint32_t nextAt = 0, freshAt = 0, noSignals = 0;
    int tolerance = 0;
    unsigned shownWait = ~0u; // The seconds to the next check on the tag.
    // The CSV log (Log to CSV): rows gathered here, appended every LogFlushMs and when the check stops.
    char logName[24] = "", log[768];
    uint16_t logUsed = 0;
    uint32_t loggedAt = 0;
    bool logOpen = false, logWarned = false; // logWarned: rows could not be written, said once a check.
    uint32_t startedAt = 0; // The check's start (the log's start_ms: its rows' times count from it).
    // Save failing captures: the files of this check, the last one's time, and Keep worst only's file
    // (replaced by a capture further outside: the new one first, then the old one deleted).
    uint32_t savedAt = 0, pendingCapture = 0; // The capture being saved (its number in the check).
    uint16_t saves = 0, worstOutside = 0, pendingOutside = 0;
    char worst[64] = "";
    enum class Pending : uint8_t { None, Record, Shot } pending = Pending::None;
    // A saved waveform being read as the reference, a slice a main-loop pass.
    struct Load {
        plot::CsvReference csv;
        plot::Trace trace;
        FIL file;
        ZlibArena memory;
        z_stream_s io{};
        uint8_t in[1024];
        char out[2048], line[176];
        uint16_t lineUsed = 0;
        bool gz = false, inflating = false, eof = false, bad = false; // bad: the compressed data was broken.
    } *load = nullptr;
};

plot::MaskGeometry ApplicationController::scopeQcGeometry() const {
    plot::MaskGeometry g;
    const auto &model = view_.waveform().model();
    const auto &v = model.viewport();
    const unsigned c = scopeQc_.channel & 1;
    g.width = v.width; g.height = v.height; g.divisions = model.verticalDivisions();
    g.triggerX = model.triggerX();
    g.zeroRow = model.storage().traces[c].zero;
    if (!model.hasFrame()) return g;
    const auto &m = model.metadata();
    const double rate = m.samplesPerSecond.denominator ? double(m.samplesPerSecond.numerator) / m.samplesPerSecond.denominator : 0;
    if (v.width > 1 && rate > 0) g.secondsPerColumn = double(v.spanQ16) / 65536.0 / (v.width - 1) / rate;
    const auto &channel = m.channels[c];
    if (channel.calibrated && g.divisions && g.height && channel.probeDenominator) {
        const double millivolts = plot::Axis::millivolts(channel, model.options().channels[c]) * channel.probeNumerator / channel.probeDenominator;
        g.voltsPerRow = millivolts / 1000.0 / (double(g.height) / g.divisions);
    }
    return g;
}

bool ApplicationController::ensureScopeQc(uint32_t now) {
    if (sqc_) return true;
    void *memory = lv_malloc(sizeof(ScopeQcWorkspace));
    if (!memory) { view_.notify(Tooltip::Critical, tr(TextId::MsgNotLoadedWaveformMemoryOrRateUnavailable), now); return false; }
    sqc_ = new (memory) ScopeQcWorkspace;
    return true;
}
ui::ScopeQcProperties ApplicationController::scopeQcList() const {
    return ui::ScopeQcProperties(scopeQc_, sqcActive_, sqcFile_).counts(sqcPasses_, sqcFails_, sqcSaved_, sqc_ ? sqc_->noSignals : 0)
        .allSteps(prefs_.scope.keys.allScaleSteps);
}
// The settings and the chosen file, kept in /openosc/SETTINGS/scope_qc.json a moment after the last change
// (not the counts, the reference or the check being on).
bool ApplicationController::loadScopeQc() {
    if (!JsonWorkspace::idle()) return false;
    JsonWorkspace::Text text;
    JsonWorkspace::Document<SettingsCapacity> document;
    if (!text || !document) return false;
    size_t bytes = 0;
    const auto result = JsonFiles::read(SettingsPath, text.data(), text.capacity(), bytes);
    if (result == JsonFiles::ReadResult::StorageError) return false;
    if (result != JsonFiles::ReadResult::Complete || deserializeJson(*document, static_cast<const char *>(text.data()), bytes)) return true;
    const auto o = document->as<JsonObjectConst>();
    plot::ScopeQcSettings s;
    s.channel = o["channel"] | uint8_t(0);
    s.source = plot::ScopeQcSettings::Source(o["reference"] | uint8_t(0));
    s.tolerance = plot::ScopeQcSettings::Tolerance(o["tolerance"] | uint8_t(0));
    s.divisionV = o["division_v"] | uint8_t(1); s.divisionH = o["division_h"] | uint8_t(1);
    s.percentV = o["percent_v"] | uint8_t(2); s.percentH = o["percent_h"] | uint8_t(1);
    s.millivolts = o["millivolts"] | uint32_t(100); s.nanoseconds = o["nanoseconds"] | uint32_t(0);
    s.save = plot::ScopeQcSettings::Save(o["save"] | uint8_t(0));
    s.saveMost = o["save_most"] | uint8_t(1); s.saveGap = o["save_gap"] | uint8_t(1); s.saveWorst = o["save_worst"] | false;
    s.stop = o["stop"] | false; s.log = o["log"] | false; s.highlight = o["highlight"] | true;
    s.every = o["every"] | uint8_t(0);
    if (o.containsKey("end_after_s") || o.containsKey("end_after_checks")) {
        s.stopAfter = plot::ScopeQcSettings::stopIndex(o["end_after_s"] | uint32_t(0), o["end_after_checks"] | uint32_t(0));
    } else { // Files before the longer list: its index into the first one (never, 10 min, 1 h, 4 h, 8 h, 24 h, 100, 1000, 10000).
        static constexpr uint32_t Seconds[] = {0, 600, 3600, 14400, 28800, 86400, 0, 0, 0};
        static constexpr uint16_t Checks[] = {0, 0, 0, 0, 0, 0, 100, 1000, 10000};
        const unsigned old = o["stop_after"] | 0u;
        s.stopAfter = old < 9 ? plot::ScopeQcSettings::stopIndex(Seconds[old], Checks[old]) : 0;
    }
    s.noSignal = plot::ScopeQcSettings::NoSignal(o["no_signal"] | uint8_t(0)); s.logPasses = o["log_passes"] | true;
    if (s.valid()) { s.normalize(); scopeQc_ = s; }
    const char *file = o["file"] | "";
    if (std::strlen(file) < sizeof sqcFile_ && !std::strchr(file, '/')) std::snprintf(sqcFile_, sizeof sqcFile_, "%s", file);
    return true;
}
bool ApplicationController::storeScopeQc() {
    if (!fs_.mounted() || fs_.readOnly() || !JsonWorkspace::idle() || storage::ensureDirectory(storage::Layout::Settings) != FR_OK) return false;
    JsonWorkspace::Text text;
    JsonWorkspace::Document<SettingsCapacity> document;
    if (!text || !document) return false;
    const auto &s = scopeQc_;
    auto o = document->to<JsonObject>();
    o["channel"] = s.channel; o["reference"] = unsigned(s.source); o["tolerance"] = unsigned(s.tolerance);
    o["division_v"] = s.divisionV; o["division_h"] = s.divisionH; o["percent_v"] = s.percentV; o["percent_h"] = s.percentH;
    o["millivolts"] = s.millivolts; o["nanoseconds"] = s.nanoseconds; o["save"] = unsigned(s.save);
    o["save_most"] = s.saveMost; o["save_gap"] = s.saveGap; o["save_worst"] = s.saveWorst;
    o["stop"] = s.stop; o["log"] = s.log; o["highlight"] = s.highlight;
    o["every"] = s.every;
    if (const uint32_t seconds = plot::ScopeQcSettings::StopSeconds[s.stopAfter % plot::ScopeQcSettings::StopCount]) o["end_after_s"] = seconds;
    if (const uint32_t checks = plot::ScopeQcSettings::StopChecks[s.stopAfter % plot::ScopeQcSettings::StopCount]) o["end_after_checks"] = checks;
    o["no_signal"] = unsigned(s.noSignal);
    o["log_passes"] = s.logPasses;
    o["file"] = sqcFile_;
    if (document->overflowed()) return false;
    const size_t bytes = serializeJson(*document, text.data(), text.capacity());
    return bytes && bytes < text.capacity() && JsonFiles::write(SettingsPath, text.data(), bytes);
}
void ApplicationController::openScopeQc(uint32_t now, unsigned row) {
    if (!timeView(view_.waveform().options().mode)) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgScopeQcTimeView), now); return; }
    if (!ensureScopeQc(now)) return;
    if (!sqcLoaded_ && fs_.mounted()) sqcLoaded_ = loadScopeQc();
    if (panel_ != Panel::ScopeQc) pushScopeReturn();
    sqc_->list = scopeQcList();
    openPanel(Panel::ScopeQc, sqc_->list, std::min(row, sqc_->list.count() - 1));
}

void ApplicationController::scopeQcKeys(uint32_t keys, uint32_t now) {
    if (!keys || !sqc_) return;
    using Row = ui::ScopeQcProperties::Row;
    auto &list = sqc_->list;
    const auto key = fieldKeys(keys, list, now);
    if (key == FieldKey::Closed || key == FieldKey::None) return;
    const Row row = list.row(navigator_.row());
    if (key == FieldKey::Committed) {
        const auto before = scopeQc_;
        scopeQc_ = list.settings();
        if (row != Row::Active) { sqcDirty_ = true; sqcChangedAt_ = now; }
        if (row == Row::Active) {
            if (list.active() && !sqcActive_) startScopeQc(now);
            else if (!list.active() && sqcActive_) stopScopeQc(now);
        } else if (sqcActive_ && (row == Row::Channel || row == Row::Reference)) {
            stopScopeQc(now); // Another reference: the check starts again from it.
            startScopeQc(now);
        } else if (sqcActive_ && (row == Row::Tolerance || row == Row::Vertical || row == Row::Horizontal))
            buildScopeQcMask(now);
        else if (sqcActive_ && row == Row::Log && scopeQc_.log != before.log) {
            if (!scopeQc_.log) scopeQcLog(nullptr, true, now);
            else scopeQcLogBand(now); // Logging from now: the band first.
        }
        if (sqcActive_) scopeQcLabel();
    } else if (key == FieldKey::Action) {
        if (row == Row::File) { pickScopeQcFile(now); return; }
        if (row == Row::Reset) {
            sqcPasses_ = sqcFails_ = sqcSaved_ = 0; sqcLastFail_ = false;
            sqc_->mask.marks(false);
            sqc_->saves = sqc_->worstOutside = 0; sqc_->savedAt = 0; sqc_->worst[0] = 0; // The limits count again (files kept).
            scopeQcLabel();
        }
        if (row == Row::Again && sqcActive_) { stopScopeQc(now); startScopeQc(now); }
    }
    const unsigned at = navigator_.row();
    sqc_->list = scopeQcList();
    openPanel(Panel::ScopeQc, sqc_->list, std::min(at, sqc_->list.count() - 1));
}

// The reference into REF (or its file read: the band follows once it is), the counts from 0.
bool ApplicationController::startScopeQc(uint32_t now) {
    if (!ensureScopeQc(now)) return false;
    auto &widget = view_.waveform();
    const unsigned c = scopeQc_.channel & 1;
    using Source = plot::ScopeQcSettings::Source;
    bool ready = false;
    if (!timeView(widget.options().mode)) view_.notify(Tooltip::Unavailable, tr(TextId::MsgScopeQcTimeView), now);
    else if (!widget.model().storage().traces[c].enabled) view_.notify(Tooltip::Unavailable, tr(TextId::MsgScopeQcChannelOff), now);
    else if (scopeQc_.source == Source::Capture) {
        ready = widget.captureReference(c);
        sqcOwnsRef_ = ready;
        if (!ready) view_.notify(Tooltip::Unavailable, tr(TextId::MsgScopeQcChannelOff), now);
    } else if (scopeQc_.source == Source::Reference) {
        ready = widget.model().hasReference();
        if (!ready) view_.notify(Tooltip::Unavailable, tr(TextId::MsgScopeQcNoRef), now);
    } else {
        if (!sqcLoaded_ && fs_.mounted()) sqcLoaded_ = loadScopeQc();
        if (!*sqcFile_) view_.notify(Tooltip::Unavailable, tr(TextId::MsgScopeQcNoFile), now);
        else if (endsWith(sqcFile_, ".RAW") || endsWith(sqcFile_, ".RAW.GZ")) view_.notify(Tooltip::Unavailable, tr(TextId::MsgScopeQcRaw), now);
        else if (beginScopeQcFile(now)) { sqcActive_ = true; return true; } // The band once it is read (serviceScopeQcFile).
        sqcActive_ = false;
        return false;
    }
    if (!ready) { sqcActive_ = false; return false; }
    // The counts from 0 before the band: its log lines say from which capture they hold.
    sqcPasses_ = sqcFails_ = sqcSaved_ = 0;
    sqcLastFail_ = false;
    sqc_->saves = sqc_->worstOutside = 0; sqc_->savedAt = 0; sqc_->worst[0] = 0;
    sqc_->startedAt = sqc_->nextAt = sqc_->freshAt = now; sqc_->noSignals = 0; sqc_->shownWait = ~0u; sqc_->logWarned = false;
    if (!buildScopeQcMask(now)) { sqcActive_ = false; return false; }
    sqcActive_ = true;
    scopeQcLabel();
    view_.notify(Tooltip::Done, tr(TextId::MsgScopeQcStarted), now);
    return true;
}
// The band around REF for the view and tolerance now; false (said) when the tolerance cannot be known.
bool ApplicationController::buildScopeQcMask(uint32_t now, bool quiet) {
    if (!sqc_) return false;
    const auto &model = view_.waveform().model();
    const auto g = scopeQcGeometry();
    int rows = 0, columns = 0;
    const int span = plot::MaskTest::span(model.storage().reference, g.width);
    if (!plot::maskTolerance(scopeQc_, g, span, rows, columns)) {
        if (!quiet) view_.notify(Tooltip::Unavailable, tr(TextId::MsgScopeQcValues), now);
        sqc_->mask.clear();
        return false;
    }
    if (!model.hasReference() || !sqc_->mask.build(model.storage().reference, model.referenceOffset(), g.width, rows, columns)) {
        if (!quiet) view_.notify(Tooltip::Unavailable, tr(TextId::MsgScopeQcNoRef), now);
        return false;
    }
    sqc_->built = g;
    sqc_->tolerance = rows;
    view_.waveform().maskOverlay({&sqc_->mask, sqc_->label, sqcLastFail_, scopeQc_.highlight});
    if (scopeQc_.log) scopeQcLogBand(now);
    return true;
}
// The band into the log (each time it is built), for OpenOSC RAW Viewer to draw it on the saved captures:
// "# band" with the view it was built for (column and row sizes, the trigger's column, the 0 V row), then
// "# band_rows" lines of top:bottom rows per column ("-": no reference there). A column x is at
// (x - trigger_x) * seconds_column from the trigger, a row y at (zero_row - y) * volts_row.
void ApplicationController::scopeQcLogBand(uint32_t now) {
    if (!sqc_ || !sqc_->mask.built()) return;
    const auto &g = sqc_->built;
    const auto &model = view_.waveform().model();
    const unsigned c = scopeQc_.channel & 1;
    char seconds[32] = "0", volts[32] = "0", line[320];
    if (g.secondsPerColumn > 0 && !Decimal::number(g.secondsPerColumn, seconds, sizeof seconds, 9)) std::snprintf(seconds, sizeof seconds, "0");
    if (g.voltsPerRow > 0 && !Decimal::number(g.voltsPerRow, volts, sizeof volts, 9)) std::snprintf(volts, sizeof volts, "0");
    int n = std::snprintf(line, sizeof line,
                          "# band,capture=%lu,width=%u,height=%u,divisions=%u,trigger_x=%d,zero_row=%d,seconds_column=%s,volts_row=%s\r\n",
                          (unsigned long)(sqcPasses_ + sqcFails_ + 1), g.width, g.height, g.divisions, g.triggerX,
                          g.zeroRow + model.positionOffset(c), seconds, volts);
    if (n > 0 && size_t(n) < sizeof line) scopeQcLog(line, false, now);
    constexpr unsigned PerLine = 24; // "-123:-123 " at most: a line stays under the log's buffer.
    const unsigned width = sqc_->mask.width();
    for (unsigned x0 = 0; x0 < width; x0 += PerLine) {
        n = std::snprintf(line, sizeof line, "# band_rows,x=%u,", x0);
        for (unsigned x = x0; x < std::min(width, x0 + PerLine) && n > 0 && size_t(n) < sizeof line - 16; ++x) {
            const int16_t lo = sqc_->mask.low(x), hi = sqc_->mask.high(x);
            n += lo == plot::MaskTest::None || hi == plot::MaskTest::None ? std::snprintf(line + n, sizeof line - n, x > x0 ? " -" : "-")
                                                                         : std::snprintf(line + n, sizeof line - n, x > x0 ? " %d:%d" : "%d:%d", lo, hi);
        }
        if (n > 0 && size_t(n) < sizeof line - 2) { std::memcpy(line + n, "\r\n", 3); scopeQcLog(line, false, now); }
    }
}
void ApplicationController::stopScopeQc(uint32_t now) {
    if (sqc_ && sqc_->load) {
        if (sqc_->load->inflating) inflateEnd(&sqc_->load->io);
        sqc_->load->memory.release();
        f_close(&sqc_->load->file);
        sqc_->load->~Load();
        lv_free(sqc_->load);
        sqc_->load = nullptr;
    }
    // The log's end line (also of a check without a FAIL, so a clean run leaves its record too).
    if (sqc_ && sqcActive_ && (sqc_->logOpen || (scopeQc_.log && sqcPasses_ + sqcFails_))) {
        char summary[128];
        std::snprintf(summary, sizeof summary, "# end=%lu,captures=%lu,passes=%lu,fails=%lu,saved=%lu,no_signal=%lu\r\n", (unsigned long)now,
                      (unsigned long)(sqcPasses_ + sqcFails_), (unsigned long)sqcPasses_, (unsigned long)sqcFails_, (unsigned long)sqcSaved_,
                      (unsigned long)(sqc_->noSignals));
        scopeQcLog(summary, true, now);
    }
    if (sqc_ && sqc_->logOpen) {
        char text[96];
        i18n::format<TextId::MsgScopeQcSavedLog>(text, sizeof text, sqc_->logName);
        view_.notify(Tooltip::Done, text, now);
        sqc_->logOpen = false;
        sqc_->logName[0] = 0;
    }
    sqcActive_ = false;
    if (sqc_) sqc_->mask.clear();
    view_.waveform().maskOverlay({});
    if (sqcOwnsRef_) view_.waveform().clearReference(); // Taken for the check: not left on the plot (REF).
    sqcOwnsRef_ = false;
}
// "PASS 12  FAIL 3" on the plot.
void ApplicationController::scopeQcLabel() {
    if (!sqc_) return;
    auto &w = *sqc_;
    int n = std::snprintf(w.label, sizeof w.label, "%s %lu  %s %lu", tr(TextId::QcPass), (unsigned long)sqcPasses_, tr(TextId::QcFail),
                          (unsigned long)sqcFails_);
    if (w.noSignals && n > 0 && size_t(n) < sizeof w.label)
        n += std::snprintf(w.label + n, sizeof w.label - n, "  %s %lu", tr(TextId::ScopeQcNoSignal), (unsigned long)w.noSignals);
    if (scopeQc_.every && sqcActive_ && w.shownWait != ~0u && n > 0 && size_t(n) < sizeof w.label)
        std::snprintf(w.label + n, sizeof w.label - n, "  \xC2\xB7 %us", w.shownWait); // "· 7s": to the next check.
    if (sqcActive_ && sqc_->mask.built()) view_.waveform().maskOverlay({&sqc_->mask, sqc_->label, sqcLastFail_, scopeQc_.highlight});
}

// A new capture shown: checked against the band (built again for another view), counted, acted on.
void ApplicationController::scopeQcFrame(uint32_t now) {
    if (!sqcActive_ || !sqc_ || sqc_->load) return;
    const auto &model = view_.waveform().model();
    if (!timeView(model.options().mode) || !model.hasFrame()) return;
    sqc_->freshAt = now; // A new capture: there is a signal.
    if (const uint32_t every = scopeQc_.everyMs()) { // Check every N s: only the first new capture from each tick.
        if (int32_t(now - sqc_->nextAt) < 0) return;
        sqc_->nextAt += every;
        if (int32_t(now - sqc_->nextAt) >= 0) sqc_->nextAt = now + every; // Late (a slow capture): from now.
    }
    const auto g = scopeQcGeometry();
    const auto &b = sqc_->built;
    if (!sqc_->mask.built() || g.width != b.width || g.height != b.height || g.divisions != b.divisions ||
        g.secondsPerColumn != b.secondsPerColumn || g.voltsPerRow != b.voltsPerRow)
        if (!buildScopeQcMask(now, true)) return;
    const unsigned c = scopeQc_.channel & 1;
    const auto r = sqc_->mask.check(model.storage().traces[c], model.positionOffset(c), g.width);
    if (!r.checked) return;
    sqcLastFail_ = !r.pass;
    // How close the capture came to the band's edge, in % of the up/down tolerance (100: as far as it).
    const unsigned margin = r.margin == plot::MaskTest::None || sqc_->tolerance <= 0 ? 100u
                          : unsigned(std::min<int>(100, std::max<int>(0, r.margin * 100 / sqc_->tolerance)));
    if (r.pass) {
        ++sqcPasses_;
        if (scopeQc_.log && scopeQc_.every && scopeQc_.logPasses) { // The periodic check's timeline: PASS rows too.
            char row[96];
            std::snprintf(row, sizeof row, "%lu,%lu,PASS,0,,%lu,%u\r\n", (unsigned long)now, (unsigned long)(sqcPasses_ + sqcFails_),
                          (unsigned long)model.metadata().sequence, margin);
            scopeQcLog(row, false, now);
        }
    } else {
        ++sqcFails_;
        if (scopeQc_.log) {
            char row[128];
            const double seconds = g.secondsPerColumn > 0 && r.first != plot::MaskTest::None ? (r.first - g.triggerX) * g.secondsPerColumn : 0;
            char at[32] = "";
            if (g.secondsPerColumn > 0) plot::Format::quantity(seconds, "s", at, sizeof at, 4);
            std::snprintf(row, sizeof row, "%lu,%lu,FAIL,%u,%s,%lu,0\r\n", (unsigned long)now, (unsigned long)(sqcPasses_ + sqcFails_),
                          unsigned(r.outside), at, (unsigned long)model.metadata().sequence);
            scopeQcLog(row, false, now);
        }
        const bool shot = scopeQc_.save == plot::ScopeQcSettings::Save::Screenshot;
        if (scopeQc_.stop) {
            data_.holdScope(true);
            // A screenshot to take: its notice once the picture is taken, not on it.
            if (!shot) view_.notify(Tooltip::Advisory, tr(TextId::MsgScopeQcStopped), now);
            else sqcStopNotice_ = true;
        }
        using Save = plot::ScopeQcSettings::Save;
        auto &w = *sqc_;
        const auto &s = scopeQc_;
        const unsigned most = plot::ScopeQcSettings::SaveMost[s.saveMost % plot::ScopeQcSettings::SaveMostCount];
        const uint32_t gapMs = s.gapAllowed(s.saveGap) ? uint32_t(plot::ScopeQcSettings::SaveGapSeconds[s.saveGap]) * 1000 : 0;
        const bool wanted = s.save != Save::Off && w.pending == ScopeQcWorkspace::Pending::None &&
            (s.saveWorst ? r.outside > w.worstOutside : (!most || w.saves < most) && (!w.saves || uint32_t(now - w.savedAt) >= gapMs));
        if (wanted && s.save == Save::Screenshot) {
            // The screen once this capture is drawn (band, marks and counts on it): serviceScopeQc.
            if (!sqcShotPending_ && !shots_.busy()) {
                view_.dismissNotice(ApplicationView::Notice::General); // No bubble over the failing capture.
                sqcShotPending_ = true; sqcShotFrame_ = display_.presented();
                w.pending = ScopeQcWorkspace::Pending::Shot; w.pendingOutside = r.outside;
                w.pendingCapture = sqcPasses_ + sqcFails_;
            }
        } else if (wanted && !data_.scopeRecording() &&
                   data_.recordScope(s.save == Save::RawGz ? ScopeRecorder::Format::RawGz : ScopeRecorder::Format::CsvGz)) {
            w.pending = ScopeQcWorkspace::Pending::Record; w.pendingOutside = r.outside;
            w.pendingCapture = sqcPasses_ + sqcFails_;
        }
    }
    scopeQcLabel();
}

// Rows into the buffer; to the file (LOGS/SQC#####.CSV, a new one each check) when full, every
// LogFlushMs, or `flush`.
void ApplicationController::scopeQcLog(const char *row, bool flush, uint32_t now) {
    if (!sqc_) return;
    auto &w = *sqc_;
    const size_t length = row ? std::strlen(row) : 0;
    if (length && !w.logUsed) w.loggedAt = now;
    const bool full = length && w.logUsed + length > sizeof w.log;
    if (flush || full || (w.logUsed && uint32_t(now - w.loggedAt) >= LogFlushMs)) {
        if (!full && length) { std::memcpy(w.log + w.logUsed, row, length); w.logUsed = uint16_t(w.logUsed + length); }
        if (w.logUsed && fs_.mounted()) {
            if (FIL *file = static_cast<FIL *>(lv_malloc(sizeof(FIL)))) {
                bool ok = false;
                if (!w.logOpen) { // A new file each check, its header first.
                    f_mkdir(storage::Layout::Logs);
                    for (unsigned n = nextScopeQcLog(); n < 100000; ++n) {
                        char path[64];
                        std::snprintf(w.logName, sizeof w.logName, "SQC%05u.CSV", n);
                        std::snprintf(path, sizeof path, "%s/%s", storage::Layout::Logs, w.logName);
                        const FRESULT result = f_open(file, path, FA_WRITE | FA_CREATE_NEW);
                        if (result == FR_EXIST) continue;
                        if (result != FR_OK) break;
                        sqcLogNumber_ = n; // The next check's file is the next number.
                        // What the check was: the reference, the band, and the time its rows count from
                        // (OpenOSC Log Viewer reads these key=value pairs).
                        static constexpr const char *References[] = {"capture", "ref", "file"}, *Tolerances[] = {"divisions", "percent", "values"};
                        const auto &q = scopeQc_;
                        using Q = plot::ScopeQcSettings;
                        char upDown[24], leftRight[24];
                        if (q.tolerance == Q::Tolerance::Divisions) {
                            std::snprintf(upDown, sizeof upDown, "%u.%u div", Q::DivisionTenthsV[q.divisionV % 5] / 10u, Q::DivisionTenthsV[q.divisionV % 5] % 10u);
                            std::snprintf(leftRight, sizeof leftRight, "%u.%u div", Q::DivisionTenthsH[q.divisionH % 5] / 10u, Q::DivisionTenthsH[q.divisionH % 5] % 10u);
                        } else if (q.tolerance == Q::Tolerance::Percent) {
                            std::snprintf(upDown, sizeof upDown, "%u %%", unsigned(Q::PercentV[q.percentV % 5]));
                            std::snprintf(leftRight, sizeof leftRight, "%u %%", unsigned(Q::PercentH[q.percentH % 5]));
                        } else {
                            plot::Format::quantity(q.millivolts / 1000.0, "V", upDown, sizeof upDown, 4);
                            plot::Format::quantity(q.nanoseconds * 1e-9, "s", leftRight, sizeof leftRight, 4);
                        }
                        static constexpr const char *NoSignals[] = {"off", "count", "fail"};
                        char head[400];
                        const int bytes = std::snprintf(head, sizeof head,
                            "# OpenOSC scope QC check,channel=CH%u,start_ms=%lu,reference=%s%s%s,tolerance=%s,up_down=%s,left_right=%s,"
                            "every_s=%u,no_signal=%s,end_after_s=%lu,end_after_checks=%u\r\n"
                            "time_ms,capture,verdict,columns_outside,first_outside,sequence,margin_pct\r\n",
                            unsigned(q.channel + 1), (unsigned long)w.startedAt, References[unsigned(q.source) % 3],
                            q.source == Q::Source::File ? ",file=" : "", q.source == Q::Source::File ? sqcFile_ : "",
                            Tolerances[unsigned(q.tolerance) % 3], upDown, leftRight, unsigned(Q::EverySeconds[q.every % Q::EveryCount]),
                            NoSignals[unsigned(q.noSignal) % 3], (unsigned long)q.stopSeconds(), unsigned(q.stopChecks()));
                        UINT written = 0;
                        w.logOpen = bytes > 0 && f_write(file, head, UINT(bytes), &written) == FR_OK && written == UINT(bytes);
                        f_close(file);
                        break;
                    }
                }
                if (w.logOpen) {
                    char path[64];
                    std::snprintf(path, sizeof path, "%s/%s", storage::Layout::Logs, w.logName);
                    UINT written = 0;
                    ok = f_open(file, path, FA_WRITE | FA_OPEN_APPEND) == FR_OK && f_write(file, w.log, w.logUsed, &written) == FR_OK &&
                         written == w.logUsed;
                    f_close(file);
                }
                lv_free(file);
                if (ok) w.logUsed = 0;
            }
        }
        w.loggedAt = now;
        if (!full) { if (w.logUsed && flush) warnScopeQcLog(now); return; } // A last write that failed: its rows are lost.
    }
    if (length && w.logUsed + length <= sizeof w.log) { std::memcpy(w.log + w.logUsed, row, length); w.logUsed = uint16_t(w.logUsed + length); }
    else if (length) warnScopeQcLog(now); // Full and not written (no card, card full): this row is lost.
}
// The log could not take its rows (no card, a full or read-only one): said once a check.
void ApplicationController::warnScopeQcLog(uint32_t now) {
    if (!sqc_ || sqc_->logWarned) return;
    sqc_->logWarned = true;
    view_.notify(Tooltip::Critical, tr(TextId::MsgCsvLoggingFailed), now);
}
// The number of the next LOGS/SQC#####.CSV: once a session, one pass over the directory for the highest
// (not a file open a number from 1, each a directory search: seconds with hundreds of logs).
unsigned ApplicationController::nextScopeQcLog() {
    if (!sqcLogNumber_) {
        DIR dir;
        FILINFO info;
        unsigned highest = 0;
        if (f_opendir(&dir, storage::Layout::Logs) == FR_OK) {
            while (f_readdir(&dir, &info) == FR_OK && info.fname[0]) {
                const char *name = info.fname;
                if (std::strlen(name) == 12 && !strncasecmp(name, "SQC", 3) && endsWith(name, ".CSV")) {
                    unsigned n = 0, i = 3;
                    for (; i < 8 && name[i] >= '0' && name[i] <= '9'; ++i) n = n * 10 + unsigned(name[i] - '0');
                    if (i == 8) highest = std::max(highest, n);
                }
            }
            f_closedir(&dir);
        }
        sqcLogNumber_ = highest;
    }
    return std::min(sqcLogNumber_ + 1, 99999u);
}

// Settings' waveform list, to choose the reference file: MENU or Right takes it, F4 back.
void ApplicationController::pickScopeQcFile(uint32_t now) {
    if (!ensureCaptures(now)) return;
    sqcPicking_ = true;
    panel_ = Panel::Captures;
    if (!captures_->refresh()) view_.notify(Tooltip::Critical, captures_->error(), now);
    showCaptures();
    refreshSoftKeys();
}
bool ApplicationController::beginScopeQcFile(uint32_t now) {
    if (!sqc_) return false;
    void *memory = lv_malloc(sizeof(ScopeQcWorkspace::Load));
    if (!memory) { view_.notify(Tooltip::Critical, tr(TextId::MsgNotLoadedWaveformMemoryOrRateUnavailable), now); return false; }
    auto *load = new (memory) ScopeQcWorkspace::Load;
    char path[96];
    std::snprintf(path, sizeof path, "%s/%s", CaptureFiles::Directory, sqcFile_);
    bool ok = f_open(&load->file, path, FA_READ) == FR_OK;
    load->gz = endsWith(sqcFile_, ".GZ");
    if (ok && load->gz) { // The 10-byte gzip header (GzipStream's: no name, no extra), then raw DEFLATE.
        uint8_t header[10];
        UINT read = 0;
        ok = f_read(&load->file, header, sizeof header, &read) == FR_OK && read == sizeof header && header[0] == 0x1f && header[1] == 0x8b &&
             header[2] == 8 && !(header[3] & 0x1e) && load->memory.claim(data_.scopeArena());
        if (ok) {
            load->memory.attach(load->io);
            ok = inflateInit2(&load->io, -InflateWindowBits) == Z_OK;
            load->inflating = ok;
        }
    }
    if (!ok) {
        if (load->inflating) inflateEnd(&load->io);
        load->memory.release();
        f_close(&load->file);
        load->~Load();
        lv_free(load);
        view_.notify(Tooltip::Critical, tr(TextId::MsgScopeQcBadFile), now);
        return false;
    }
    load->csv.begin(scopeQc_.channel, scopeQcGeometry());
    sqc_->load = load;
    char text[96];
    i18n::format<TextId::MsgScopeQcLoading>(text, sizeof text, sqcFile_);
    view_.notify(Tooltip::Progress, text, now);
    return true;
}
// A slice of the file a pass: its text split in lines for the CSV reference; at its end, the REF trace
// and the band.
void ApplicationController::serviceScopeQcFile(uint32_t now) {
    auto &l = *sqc_->load;
    // One slice (2 KiB of the file's text) into lines for the CSV reference.
    const auto slice = [&l] {
        size_t produced = 0;
        if (!l.gz) {
            UINT read = 0;
            if (f_read(&l.file, l.out, sizeof l.out, &read) != FR_OK) l.eof = true;
            produced = read;
            if (read < sizeof l.out) l.eof = true;
        } else {
            if (!l.io.avail_in && !l.eof) {
                UINT read = 0;
                if (f_read(&l.file, l.in, sizeof l.in, &read) != FR_OK || !read) l.eof = true;
                l.io.next_in = l.in; l.io.avail_in = read;
            }
            l.io.next_out = reinterpret_cast<Bytef *>(l.out); l.io.avail_out = sizeof l.out;
            const int result = inflate(&l.io, Z_NO_FLUSH);
            produced = sizeof l.out - l.io.avail_out;
            if (result != Z_OK && result != Z_BUF_ERROR && result != Z_STREAM_END) l.bad = true; // Not a part of the file as the reference.
            if (result == Z_STREAM_END || l.bad || (l.eof && !produced)) l.eof = true;
        }
        for (size_t i = 0; i < produced; ++i) {
            const char ch = l.out[i];
            if (ch == '\n') { l.csv.feedLine(l.line, l.lineUsed && l.line[l.lineUsed - 1] == '\r' ? l.lineUsed - 1 : l.lineUsed); l.lineUsed = 0; }
            else if (l.lineUsed < sizeof l.line) l.line[l.lineUsed++] = ch;
        }
    };
    const uint32_t began = Board::milliseconds();
    do slice(); while (!l.eof && uint32_t(Board::milliseconds() - began) < LoadSliceMs);
    if (!l.eof) return;
    finishScopeQcFile(now);
}
// The file read: the REF trace and the band, or why not.
void ApplicationController::finishScopeQcFile(uint32_t now) {
    auto &l = *sqc_->load;
    if (l.lineUsed) l.csv.feedLine(l.line, l.lineUsed);
    const bool done = !l.bad && l.csv.finish(l.trace);
    const auto issue = l.csv.issue();
    if (done) {
        const unsigned c = scopeQc_.channel & 1;
        view_.waveform().loadReference(l.trace, view_.waveform().model().positionOffset(c));
        sqcOwnsRef_ = true;
    }
    if (l.inflating) inflateEnd(&l.io);
    l.memory.release();
    f_close(&l.file);
    l.~Load();
    lv_free(sqc_->load);
    sqc_->load = nullptr;
    if (!done) {
        using I = plot::CsvReference::Issue;
        view_.notify(Tooltip::Unavailable, tr(issue == I::NoVolts ? TextId::MsgScopeQcNoVolts : issue == I::OffScreen ? TextId::MsgScopeQcOffScreen
                                              : TextId::MsgScopeQcBadFile), now);
        sqcActive_ = false;
        if (panel_ == Panel::ScopeQc) openScopeQc(now, navigator_.row());
        return;
    }
    sqc_->saves = sqc_->worstOutside = 0; sqc_->savedAt = 0; sqc_->worst[0] = 0;
    sqc_->startedAt = sqc_->nextAt = sqc_->freshAt = now; sqc_->noSignals = 0; sqc_->shownWait = ~0u; sqc_->logWarned = false;
    sqcPasses_ = sqcFails_ = sqcSaved_ = 0;
    sqcLastFail_ = false;
    if (!buildScopeQcMask(now)) { sqcActive_ = false; return; }
    scopeQcLabel();
    view_.notify(Tooltip::Done, tr(TextId::MsgScopeQcStarted), now);
}

// Each pass: a file being read; the log's buffer out in time; the workspace freed once unused; off
// outside the Scope's time view.
// Check every N s: the seconds to the next check on the tag. No signal: no new capture for the interval,
// two screens and 2 s more (while not held). Stop after: the time or the checks reached, the check ends.
void ApplicationController::serviceScopeQcTiming(uint32_t now) {
    auto &w = *sqc_;
    const auto &q = scopeQc_;
    using Q = plot::ScopeQcSettings;
    if (q.everyMs()) {
        const int32_t left = int32_t(w.nextAt - now);
        const unsigned wait = left > 0 ? unsigned((left + 999) / 1000) : 0;
        if (wait != w.shownWait) { w.shownWait = wait; scopeQcLabel(); }
    }
    if (q.noSignal != Q::NoSignal::Off && !data_.scopeHeld()) {
        const double screen = w.built.secondsPerColumn * w.built.width;
        const uint32_t timeout = q.everyMs() + uint32_t(std::min(2.0 * screen, 600.0) * 1000) + 2000;
        if (uint32_t(now - w.freshAt) >= timeout) {
            w.freshAt = now;
            if (q.everyMs()) w.nextAt = now; // The next capture that comes is checked at once.
            ++w.noSignals;
            const bool fail = q.noSignal == Q::NoSignal::Fail;
            if (fail) { ++sqcFails_; sqcLastFail_ = true; }
            if (q.log) {
                char row[64];
                std::snprintf(row, sizeof row, "%lu,,NOSIGNAL,,,,\r\n", (unsigned long)now);
                scopeQcLog(row, false, now);
            }
            if (fail && q.stop) {
                data_.holdScope(true);
                view_.notify(Tooltip::Advisory, tr(TextId::MsgScopeQcStopped), now);
            } else view_.notify(Tooltip::Advisory, tr(TextId::MsgScopeQcNoSignal), now);
            scopeQcLabel();
        }
    }
    // End after: a missed tick (No signal counted) is one of the checks too, so N checks take N intervals.
    const uint32_t checks = sqcPasses_ + sqcFails_ + (q.noSignal == Q::NoSignal::Count ? w.noSignals : 0);
    if ((q.stopSeconds() && uint32_t(now - w.startedAt) >= q.stopSeconds() * 1000u) || (q.stopChecks() && checks >= q.stopChecks())) {
        stopScopeQc(now);
        view_.notify(Tooltip::Done, tr(TextId::MsgScopeQcFinished), now);
    }
}

void ApplicationController::serviceScopeQc(uint32_t now) {
    if (sqcDirty_ && uint32_t(now - sqcChangedAt_) >= 1000) {
        if (storeScopeQc()) sqcDirty_ = false;
        else sqcChangedAt_ = now; // Busy or not mounted: later.
    }
    if (sqcShotPending_ && display_.presented() != sqcShotFrame_) { // The failing capture is on screen.
        sqcShotPending_ = false;
        if (!shots_.busy()) startScreenshot(now);
        if (!shots_.busy() && sqc_) sqc_->pending = ScopeQcWorkspace::Pending::None; // Refused: nothing saved.
    }
    if (sqcStopNotice_ && !sqcShotPending_) { // Stop on FAIL's notice, after its screenshot was taken.
        sqcStopNotice_ = false;
        view_.notify(Tooltip::Advisory, tr(TextId::MsgScopeQcStopped), now);
    }
    if (!sqc_) return;
    if (sqcActive_ && !sqc_->load) serviceScopeQcTiming(now);
    if (!sqc_) return;
    // A save of this check finished: counted; Keep worst only deletes the file it replaces.
    auto &w = *sqc_;
    const bool recordDone = w.pending == ScopeQcWorkspace::Pending::Record && !data_.scopeRecording();
    const bool shotDone = w.pending == ScopeQcWorkspace::Pending::Shot && !sqcShotPending_ && !shots_.busy();
    if (recordDone || shotDone) {
        const bool ok = recordDone ? data_.scopeRecordStatus() == DataStatus::Ok : !shots_.error();
        const char *path = recordDone ? data_.scopeRecorder().path() : shots_.path();
        w.pending = ScopeQcWorkspace::Pending::None;
        if (ok && path && *path) {
            ++sqcSaved_; ++w.saves; w.savedAt = now;
            // Which file holds which capture (OpenOSC RAW Viewer opens them from the log).
            const bool logged = sqcActive_ && scopeQc_.log;
            const auto name = [](const char *p) { const char *slash = std::strrchr(p, '/'); return slash ? slash + 1 : p; };
            if (logged) {
                char line[128];
                const int n = std::snprintf(line, sizeof line, "# saved,capture=%lu,file=%s,outside=%u\r\n", (unsigned long)w.pendingCapture,
                                            name(path), unsigned(w.pendingOutside));
                if (n > 0 && size_t(n) < sizeof line) scopeQcLog(line, false, now);
            }
            if (scopeQc_.saveWorst) {
                if (*w.worst && std::strcmp(w.worst, path) && f_unlink(w.worst) == FR_OK && logged) {
                    char line[96];
                    const int n = std::snprintf(line, sizeof line, "# deleted,file=%s\r\n", name(w.worst));
                    if (n > 0 && size_t(n) < sizeof line) scopeQcLog(line, false, now);
                }
                std::snprintf(w.worst, sizeof w.worst, "%s", path);
                w.worstOutside = w.pendingOutside;
                sqcSaved_ = 1;
            }
        }
    }
    if (sqc_->load) serviceScopeQcFile(now);
    if (sqcActive_ && (state_.mode != MeasurementMode::Oscilloscope || !timeView(view_.waveform().options().mode))) stopScopeQc(now);
    if (sqcActive_ && sqc_->logUsed) scopeQcLog(nullptr, false, now);
    if (!sqcActive_ && panel_ != Panel::ScopeQc && !sqcPicking_ && !sqc_->load && w.pending == ScopeQcWorkspace::Pending::None) {
        sqc_->~ScopeQcWorkspace();
        lv_free(sqc_);
        sqc_ = nullptr;
    }
}
} // namespace openosc
