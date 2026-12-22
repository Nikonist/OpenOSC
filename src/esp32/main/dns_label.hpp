#pragma once
#include <cstddef>

// ASCII DNS labels, as the module's own hostname and the trusted SCPI hostnames are checked.
namespace openosc::companion::dns {
inline constexpr size_t LabelBytes = 63;
constexpr bool digit(char c) { return c >= '0' && c <= '9'; }
constexpr bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
constexpr bool hex(char c) { return digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
constexpr char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; }

// An LDH label: 1-63 letters, digits and inner hyphens.
constexpr bool validLabel(const char *label, size_t size) {
    if (!size || size > LabelBytes || label[0] == '-' || label[size - 1] == '-') return false;
    for (size_t i = 0; i < size; ++i)
        if (!letter(label[i]) && !digit(label[i]) && label[i] != '-') return false;
    return true;
}

// Browsers read a host whose last label is a number (decimal or 0x hex) as an IPv4 address.
constexpr bool numericLabel(const char *label, size_t size) {
    size_t i = size >= 2 && label[0] == '0' && (label[1] == 'x' || label[1] == 'X') ? 2 : 0;
    const bool hexadecimal = i == 2;
    for (; i < size; ++i)
        if (!(hexadecimal ? hex(label[i]) : digit(label[i]))) return false;
    return true;
}
}
