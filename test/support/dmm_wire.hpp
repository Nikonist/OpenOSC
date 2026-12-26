#pragma once
// A packet of the DMM controller from the display it encodes, for the tests that feed dmm::Session.
#include "openosc/measurement/dmm/packet.hpp"
#include "openosc/measurement/dmm/result.hpp"
#include <cstdint>

namespace dmm_test {
using openosc::dmm::Decoder;
using openosc::dmm::Kind;
using openosc::dmm::Packet;
enum Flag : unsigned { Automatic = 1, Hold = 2, Relative = 4 };
// The packet the controller sends for "[-]1.2345" (at most five positions, blanks in front) and a unit.
struct Wire {
    uint8_t bytes[Packet::Bytes]{};
    Wire(const char *text, const char *unit, Kind kind, unsigned flags = Automatic) {
        uint8_t *p = bytes + 1;
        bytes[0] = 0xff;
        const bool negative = *text == '-' && text[1] >= '0' && text[1] <= '9';
        if (negative) ++text;
        unsigned length = 0;
        for (const char *c = text; *c; ++c) length += *c != '.';
        unsigned position = 5 - length;
        bool point = false;
        for (const char *c = text; *c; ++c) {
            if (*c == '.') { point = true; continue; }
            p[4 - position] = uint8_t(segments(*c) | (point ? 0x10 : 0));
            point = false;
            ++position;
        }
        if (negative) p[4] |= 0x10;
        p[10] = uint8_t((kind == Kind::Dc ? 0x10 : kind == Kind::Ac ? 0x40 : 0) | (flags & Automatic ? 4 : 0) | (flags & Hold ? 0x80 : 0));
        p[9] = flags & Relative ? 0x20 : 0;
        for (const char *c = unit; *c; ++c) p[15] |= *c == 'm' ? 8 : *c == 'V' ? 2 : *c == 'A' ? 1 : *c == '&' ? 0x40 : *c == 'K' ? 0x20 : 0;
        if (*unit == 'x') p[14] = 0x10; // The controller's own temperature.
        unsigned checksum = 255;
        for (unsigned i = 1; i <= 15; ++i) {
            checksum += bytes[i];
            checksum = (checksum & 255) + (checksum >> 8);
        }
        bytes[17] = uint8_t(checksum + bytes[16]);
    }
    static uint8_t segments(char c) {
        for (unsigned s = 0; s < 256; ++s)
            if (!(s & 0x10) && Decoder::character(uint8_t(s)) == c) return uint8_t(s);
        return 0;
    }
};
} // namespace dmm_test
