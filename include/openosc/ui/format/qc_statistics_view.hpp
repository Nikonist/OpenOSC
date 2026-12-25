#pragma once
#include "openosc/measurement/dmm/qc_statistics.hpp"
#include "openosc/i18n/text_id.hpp"
#include <cstddef>
#include <cstdint>

namespace openosc::ui {
// Measurement > QC check > Statistics, and a saved QC log's (QC log files, F1), made by Nikonist: the
// QcStatistics summary as the page's lines (ApplicationView::qcStatistics draws them over the histogram).
struct QcStatisticsView {
    char title[64]{};
    char lines[3][96]{}; // Parts and verdicts; mean and sigma; min and max.
    const char *comment = nullptr; // What Cp and Cpk say (Verdict), from the catalogue; nullptr: no parts.
    char cp[12]{}, cpk[12]{}; // "2.08", or "--": shown on F2 and F3 (ApplicationController::qcStatisticsSoftKeys).
    char footer[96]{};   // All parts / the last N, and a few-parts note.
    char footerShort[96]{}; // The same with the short few-parts note, for a language where the footer is too wide.
    uint32_t bins[dmm::QcStatistics::Bins]{};
    bool below = false, above = false, nominal = false, empty = true;
    dmm::QcStatistics::Capability capability = dmm::QcStatistics::Capability::None, cpCapability = dmm::QcStatistics::Capability::None; // Cpk's, Cp's.
    dmm::QcStatistics::Verdict verdict = dmm::QcStatistics::Verdict::None;
    // Resistance and capacitance check parts; voltage, current and temperature check readings (the
    // page's words follow: "Parts 50" / "Readings 50", "parts will fail" / "readings out of limits").
    static bool parts(dmm::Function function) { return function == dmm::Function::Resistance || function == dmm::Function::Capacitance; }
    static i18n::TextId verdictText(dmm::QcStatistics::Verdict verdict, bool parts = true);
    // `source`: what the summary is of ("All parts", "Last 50 parts", "QC00012.CSV"); `nominal`: the
    // tolerance method (its nominal is the middle of the limits, marked on the histogram).
    static QcStatisticsView make(const dmm::QcStatistics::Summary &summary, dmm::Function function, bool fahrenheit,
                                 const char *title, const char *source, bool nominal);
};
} // namespace openosc::ui
