#pragma once
#include "dns_label.hpp"

namespace openosc::companion {
// The Wireless Module's name on the network (GitHub #701): the DHCP client name a router lists and the
// module's <name>.local address. One DNS label of letters, digits and inner hyphens, kept in lowercase.
// A name that is a number is refused, as browsers read it as an IPv4 address.
struct Hostname {
    static constexpr size_t Bytes = 32; // The limit of esp_netif_set_hostname. A DNS label allows 63.
    static constexpr char Default[] = "openosc";
    using Text = char[Bytes + 1];
    // Writes the name without surrounding blanks and in lowercase. False for an invalid name: out is as it was.
    static constexpr bool normalize(const char *input, Text &out) {
        const auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
        while (blank(*input)) ++input;
        size_t size = 0;
        while (input[size]) ++size;
        while (size && blank(input[size - 1])) --size;
        if (size > Bytes || !dns::validLabel(input, size) || dns::numericLabel(input, size)) return false;
        for (size_t i = 0; i < size; ++i) out[i] = dns::lower(input[i]);
        out[size] = '\0';
        return true;
    }
};
static_assert(sizeof Hostname::Default <= sizeof(Hostname::Text));
}
