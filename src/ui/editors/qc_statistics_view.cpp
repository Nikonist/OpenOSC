#include "openosc/ui/format/qc_statistics_view.hpp"
#include "openosc/data/decimal.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/format/qc_text.hpp"
#include <algorithm>
#include <cstdio>

namespace openosc::ui {
namespace {
// No float printf in the firmware (newlib-nano): "1.42" by Decimal.
void ratio(double value, char *output, size_t capacity) {
    if (!Decimal::fixed(std::max(-999.99, std::min(value, 999.99)), 2, output, capacity)) std::snprintf(output, capacity, "--");
}
} // namespace
i18n::TextId QcStatisticsView::verdictText(dmm::QcStatistics::Verdict verdict, bool parts) {
    using V = dmm::QcStatistics::Verdict;
    switch (verdict) {
    case V::Good: return TextId::QcVerdictGood;
    case V::NearUpper: return TextId::QcVerdictNearUpper;
    case V::NearLower: return TextId::QcVerdictNearLower;
    case V::FailUpper: return parts ? TextId::QcVerdictFailUpper : TextId::QcVerdictFailUpperReadings;
    case V::FailLower: return parts ? TextId::QcVerdictFailLower : TextId::QcVerdictFailLowerReadings;
    case V::Tight: return TextId::QcVerdictTight;
    case V::TightOff: return parts ? TextId::QcVerdictTightOff : TextId::QcVerdictTightOffReadings;
    case V::Wide: return parts ? TextId::QcVerdictWide : TextId::QcVerdictWideReadings;
    default: return TextId::QcVerdictNone;
    }
}
QcStatisticsView QcStatisticsView::make(const dmm::QcStatistics::Summary &s, dmm::Function function, bool fahrenheit,
                                        const char *title, const char *source, bool nominal) {
    QcStatisticsView v;
    const bool counted = parts(function); // Parts, or readings.
    std::snprintf(v.title, sizeof v.title, "%s", title);
    v.nominal = nominal;
    v.empty = s.count == 0;
    std::copy(s.bins, s.bins + dmm::QcStatistics::Bins, v.bins);
    v.below = s.below;
    v.above = s.above;
    v.capability = s.capability();
    v.cpCapability = s.cpCapability();
    v.verdict = s.verdict();
    std::snprintf(v.cp, sizeof v.cp, "--");
    std::snprintf(v.cpk, sizeof v.cpk, "--");
    if (v.empty) {
        std::snprintf(v.lines[0], sizeof v.lines[0], "%s", tr(counted ? TextId::QcNoParts : TextId::QcNoReadings));
        std::snprintf(v.footer, sizeof v.footer, "%s", source);
        std::snprintf(v.footerShort, sizeof v.footerShort, "%s", source);
        return v;
    }
    const unsigned long permille = (unsigned long)((uint64_t(s.passes) * 1000 + s.count / 2) / s.count);
    std::snprintf(v.lines[0], sizeof v.lines[0], "%s %lu   %s %lu (%lu.%lu %%)   %s %lu", tr(counted ? TextId::QcParts : TextId::QcReadings), (unsigned long)s.count,
                  tr(TextId::QcPass), (unsigned long)s.passes, permille / 10, permille % 10, tr(TextId::QcFail), (unsigned long)s.fails);
    char a[32], b[32];
    QcText::value(function, s.mean, a, sizeof a, fahrenheit);
    if (s.count >= 2) QcText::spread(function, s.sigma, b, sizeof b, fahrenheit);
    else std::snprintf(b, sizeof b, "--");
    std::snprintf(v.lines[1], sizeof v.lines[1], "%s %s   %s %s", tr(TextId::QcMean), a, tr(TextId::QcSigma), b);
    QcText::value(function, s.minimum, a, sizeof a, fahrenheit);
    QcText::value(function, s.maximum, b, sizeof b, fahrenheit);
    std::snprintf(v.lines[2], sizeof v.lines[2], "%s %s   %s %s", tr(TextId::QcLow), a, tr(TextId::QcHigh), b);
    if (s.capable) { ratio(s.cp, v.cp, sizeof v.cp); ratio(s.cpk, v.cpk, sizeof v.cpk); }
    v.comment = tr(verdictText(v.verdict, counted));
    if (s.count < dmm::QcStatistics::FewParts) {
        std::snprintf(v.footer, sizeof v.footer, "%s  |  %s", source, tr(counted ? TextId::QcFewParts : TextId::QcFewReadings));
        std::snprintf(v.footerShort, sizeof v.footerShort, "%s  |  %s", source, tr(counted ? TextId::QcFewParts : TextId::QcFewReadings, i18n::Variant::Short));
    } else {
        std::snprintf(v.footer, sizeof v.footer, "%s", source);
        std::snprintf(v.footerShort, sizeof v.footerShort, "%s", source);
    }
    return v;
}
} // namespace openosc::ui
