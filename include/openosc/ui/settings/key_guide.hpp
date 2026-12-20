#pragma once
#include "openosc/i18n/text.hpp"
#include "openosc/instrument/mode.hpp"
#include "openosc/settings/scope_keys.hpp"
#include "openosc/settings/meter_f4.hpp"
#include <cstddef>

namespace openosc::ui {
// Settings > Keys & tips > Key guide (GitHub #201 menu map): what each physical key does on the screen
// of a measurement mode, tapped and held, as its key handlers do it with the saved Scope shortcuts (the
// AUTO profile, the F1-F4 holds). Row 2k is key k tapped, row 2k + 1 the same key held. The
// shortcut choices' names are also Settings > Keys & tips > Scope shortcuts' options.
class KeyGuide {
public:
    enum class Key : uint8_t { F1, F2, F3, F4, Mode, Menu, Hold, Rel, Auto, Count };
    static constexpr unsigned HoldMode = 2 * unsigned(Key::Count), Rows = HoldMode + 1;
    static void name(unsigned row, char *output, size_t capacity);    // "F2", "F2 hold" (the key as printed).
    static void value(unsigned row, MeasurementMode mode, const ScopeKeys &keys, char *output, size_t capacity, MeterF4 f4 = {});
    static TextId modeName(MeasurementMode mode);                      // The page's header: whose keys.
    static void shortcutName(unsigned index, char *output, size_t capacity);
};
} // namespace openosc::ui
