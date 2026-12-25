#include "openosc/application/controller.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/platform/input.hpp"
#include "openosc/ui/format/qc_statistics_view.hpp"
#include <cstdio>
#include <new>

// QC check > Statistics (docs/DMM_QC_CHECK.md#statistics), made by Nikonist: the parts counted since the
// limits were set (all of them, or the last N: F1), Cp and Cpk on F2 and F3; and a saved log's
// (QC log files, F1 on a file): all its parts or the last N (F1), the arrows to the previous or next log.
namespace openosc {
void ApplicationController::openQcStatistics() {
    qcStatsFile_ = false;
    panel_ = Panel::QcStatistics;
    showQcStatistics();
}
// A saved log's page: its statistics stay allocated (about 1 KiB) while the page is open, so F1 changes the
// parts at once; the arrows read the previous or next log in the list.
void ApplicationController::openQcFileStatistics(uint32_t now) {
    if (!qcFiles_) return;
    if (!qcFileStats_) {
        void *memory = lv_malloc(sizeof(dmm::QcStatistics));
        if (!memory) { view_.notify(Tooltip::Critical, tr(TextId::MsgNotEnoughMemoryForTheSessionList), now); return; }
        qcFileStats_ = new (memory) dmm::QcStatistics;
    }
    qcFileWindow_ = 0;
    if (!loadQcFileStatistics(now)) { freeQcFileStatistics(); return; }
    qcStatsFile_ = true;
    panel_ = Panel::QcStatistics;
    showQcStatistics();
}
bool ApplicationController::loadQcFileStatistics(uint32_t now) {
    if (!qcFiles_ || !qcFileStats_) return false;
    const char *name = qcFiles_->selectedName();
    std::snprintf(qcFileName_, sizeof qcFileName_, "%s", name ? name : "");
    if (qcFiles_->statistics(*qcFileStats_, qcFileFunction_, qcFileTolerance_)) return true;
    view_.notify(Tooltip::Critical, qcFiles_->error() ? qcFiles_->error() : tr(TextId::MsgFileReadFailed), now);
    return false;
}
void ApplicationController::freeQcFileStatistics() {
    if (!qcFileStats_) return;
    qcFileStats_->~QcStatistics();
    lv_free(qcFileStats_);
    qcFileStats_ = nullptr;
}
// "All parts", "Last 50 readings": what the page is of.
void ApplicationController::qcSource(char *output, size_t capacity, unsigned window, bool parts) {
    if (!window) std::snprintf(output, capacity, "%s", tr(parts ? TextId::QcAllParts : TextId::QcAllReadings));
    else if (parts) i18n::format<TextId::QcLastParts>(output, capacity, i18n::Integer(long(window)));
    else i18n::format<TextId::QcLastReadings>(output, capacity, i18n::Integer(long(window)));
}
void ApplicationController::showQcStatistics() {
    if (!uiReady_) return;
    char title[64], source[48];
    if (qcStatsFile_) {
        if (!qcFileStats_) return;
        std::snprintf(title, sizeof title, "%s: %s", tr(TextId::QcStatistics), qcFileName_);
        const unsigned window = dmm::QcStatistics::window(qcFileWindow_);
        qcSource(source, sizeof source, window, ui::QcStatisticsView::parts(qcFileFunction_)); // The file is in the title.
        showQcStatisticsView(ui::QcStatisticsView::make(qcFileStats_->summary(window), qcFileFunction_, prefs_.meter.temperature.fahrenheit,
                                                        title, source, qcFileTolerance_));
        return;
    }
    std::snprintf(title, sizeof title, "%s", tr(TextId::QcStatistics));
    const unsigned window = dmm::QcStatistics::window(qc_.statisticsWindow);
    qcSource(source, sizeof source, window, ui::QcStatisticsView::parts(qc_.function));
    double lower = 0, upper = 0;
    // Limits changed since the last part: nothing yet for them.
    const bool current = qc_.bounds(lower, upper) && qcStats_.limits(lower, upper);
    const auto summary = current ? qcStats_.summary(window) : dmm::QcStatistics::Summary{};
    showQcStatisticsView(ui::QcStatisticsView::make(summary, qc_.function, prefs_.meter.temperature.fahrenheit, title, source,
                                                    qc_.mode == dmm::QcMode::Tolerance));
}
// The page, and Cp and Cpk for F2 and F3 (their grades colour the cards).
void ApplicationController::showQcStatisticsView(const ui::QcStatisticsView &view) {
    std::snprintf(qcCp_, sizeof qcCp_, "%s", view.cp);
    std::snprintf(qcCpk_, sizeof qcCpk_, "%s", view.cpk);
    qcCpGrade_ = view.cpCapability;
    qcCpkGrade_ = view.capability;
    view_.qcStatistics(view);
}
// F1 the window (all parts, the last 25 .. 200; live: kept with the function's QC settings); F2 and F3
// show Cp and Cpk (Cpk on DMM is a row of the QC check menu); a log: the arrows to the previous or next log. F4 back where the page was opened
// from (the QC parameters, or the list of logs, on the log shown last).
void ApplicationController::qcStatisticsKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    if (keys & Keypad::F4) {
        if (qcStatsFile_ && qcFiles_) { qcStatsFile_ = false; freeQcFileStatistics(); panel_ = Panel::QcFiles; showQcFiles(); return; }
        qcStatsFile_ = false;
        openMeterQc(qcFromHold_, qcEditor_.index(ui::MeterQcProperties::Row::Statistics));
        return;
    }
    if (qcStatsFile_) {
        if (keys & Keypad::F1) {
            qcFileWindow_ = uint8_t((qcFileWindow_ + 1) % dmm::QcSettings::StatisticsWindows);
            showQcStatistics();
            return;
        }
        const int step = keys & (Keypad::Down | Keypad::Right) ? 1 : keys & (Keypad::Up | Keypad::Left) ? -1 : 0;
        if (!step || !qcFiles_ || !qcFiles_->move(step)) return; // The first or last log: stays.
        if (!loadQcFileStatistics(now)) { qcStatsFile_ = false; freeQcFileStatistics(); panel_ = Panel::QcFiles; showQcFiles(); return; }
        showQcStatistics();
        return;
    }
    if (!(keys & Keypad::F1)) return; // F2 and F3 show Cp and Cpk.
    auto next = qc_;
    next.statisticsWindow = uint8_t((qc_.statisticsWindow + 1) % dmm::QcSettings::StatisticsWindows);
    applyMeterQc(next, now);
    showQcStatistics();
}
ui::SoftKeys ApplicationController::qcStatisticsSoftKeys() const {
    static constexpr const char *Windows[] = {"", "25", "50", "100", "200"};
    static_assert(sizeof Windows / sizeof *Windows == dmm::QcSettings::StatisticsWindows);
    const unsigned window = qcStatsFile_ ? qcFileWindow_ : qc_.statisticsWindow;
    ui::SoftKeys keys;
    const TextId what = ui::QcStatisticsView::parts(qcStatsFile_ ? qcFileFunction_ : qc_.function) ? TextId::QcParts : TextId::QcReadings;
    keys.keys[0] = window ? ui::SoftKey{what, Windows[window], true} : ui::SoftKey{what, TextId::MsgAll, true};
    keys.keys[3] = {TextId::Back, "", true};
    // Cp and Cpk, white on their grade: dark green from 1.33, dark amber from 1.0, red below; "--" plain.
    const auto fill = [](dmm::QcStatistics::Capability grade) {
        using C = dmm::QcStatistics::Capability;
        return grade == C::Capable ? 0x15803du : grade == C::Marginal ? 0xa16207u : grade == C::Poor ? 0xb91c1cu : ui::SoftKey::NoFill;
    };
    keys.keys[1] = {"Cp", qcCp_, false, ui::SoftSign::None, fill(qcCpGrade_)};
    keys.keys[2] = {"Cpk", qcCpk_, false, ui::SoftSign::None, fill(qcCpkGrade_)};
    return keys;
}
} // namespace openosc
