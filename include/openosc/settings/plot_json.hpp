#pragma once
#include "openosc/ui/scope/options.hpp"
#include <ArduinoJson.h>

namespace openosc {
class PlotJson {
public:
    static bool parse(JsonObjectConst object,plot::Options& output);
    static void encode(JsonObject object,const plot::Options& options);
private:
    static constexpr const char *MathNames[] = {
        "off", "add", "subtract", "multiply", "divide", "integral", "derivative", "lowpass", "highpass",
        "notch50", "notch60", "average"};
    static_assert(sizeof MathNames / sizeof *MathNames == unsigned(plot::Math::Count));
    static constexpr const char *DelayLabels[] = {"off", "auto", "always"};
    static_assert(sizeof DelayLabels / sizeof *DelayLabels == unsigned(plot::DelayLabel::Count));
    static constexpr const char *Grades[] = {"off", "colors", "mono", "phosphor", "phosphor_auto", "phosphor_soft"};
    static_assert(sizeof Grades / sizeof *Grades == unsigned(plot::Grade::Count));
};
}
