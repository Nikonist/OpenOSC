#pragma once
#include "openosc/measurement/dmm/function.hpp"

namespace openosc::dmm {
// What the temperature's sensor needs of the DMM (GitHub #641): a thermocouple reads mV DC and an RTD
// resistance, so a change between them moves a shown temperature to the other function, once the command
// under way has ended. An RTD found in a manual range then needs AUTO: a temperature has no range of its own
// to change, and most of the resistance ranges cannot show its curve. One AUTO a selection, never repeated.
class SensorSwitch {
public:
    enum class Action : uint8_t { None, Select, Auto };
    void changed() { step_ = Step::Function; }
    void selected(bool rtd) { step_ = rtd ? Step::Range : Step::None; } // A function selection was accepted.
    bool pending() const { return step_ == Step::Function; }
    // Select is given until selected(): a refused selection is asked for again.
    Action poll(bool temperature, bool busy, DataStatus selection, const Result &latest) {
        if (step_ == Step::None || busy) return Action::None;
        if (temperature && step_ == Step::Function) return Action::Select;
        step_ = Step::None;
        return temperature && selection == DataStatus::Ok && latest.range == RangeMode::Manual &&
               Functions::identify(latest) == Function::Resistance ? Action::Auto : Action::None;
    }

private:
    enum class Step : uint8_t { None, Function, Range };
    Step step_ = Step::None;
};
} // namespace openosc::dmm
