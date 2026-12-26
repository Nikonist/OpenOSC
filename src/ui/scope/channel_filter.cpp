#include "openosc/ui/scope/channel_filter.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/scope/format.hpp"
#include <cstdio>

namespace openosc::plot {
void formatCutoff(double hz, char *output, size_t capacity) {
    Format::quantity(hz, "Hz", output, capacity);
}
void describeFilter(const ChannelFilter &filter, char *output, size_t capacity, bool cutoff) {
    static constexpr TextId names[] = {TextId::Off, TextId::ControlsMathLowPass, TextId::ControlsMathHighPass,
                                       TextId::ControlsMathNotch50, TextId::ControlsMathNotch60};
    static_assert(sizeof names / sizeof *names == unsigned(FilterKind::Count));
    if (!capacity) return;
    const char *name = tr(names[unsigned(filter.kind())]);
    if (!cutoff || !filter.passes()) { std::snprintf(output, capacity, "%s", name); return; }
    char frequency[24];
    formatCutoff(filter.cutoffHz(), frequency, sizeof frequency);
    std::snprintf(output, capacity, "%s %s", name, frequency);
}
} // namespace openosc::plot
