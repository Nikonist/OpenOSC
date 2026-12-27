#pragma once
#include <cstddef>
#include <cstdint>

namespace openosc::scpi {
class Header {
public:
    static bool matches(const char *actual, const char *pattern, unsigned *suffix = nullptr);
    static bool word(const char *actual, const char *pattern);
    static bool boolean(const char *argument, bool &value);
    // A file name the firmware opens by name in one of its folders: not empty, no leading '.', no trailing
    // '.' or space (FatFs drops them), none of / \ : * ? " < > |, and not a .TMP (a file being written).
    static bool plainName(const char *name);
    // A quoted plainName at `text` (1..size-1 characters), copied to `name`; `text` moves past the closing
    // quote. 0 or the SCPI error: -109 missing, -104 not a string, -257 not a plain name or too long.
    static int quoted(const char *&text, char *name, size_t size);
    enum class Unit { Scalar, Voltage, Current, Time, Frequency, Percent }; // Current: a current probe's channel.
    static bool number(const char *argument, double &value, Unit unit = Unit::Scalar);
};
} // namespace openosc::scpi
