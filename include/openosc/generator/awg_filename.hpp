#pragma once
#include <cstddef>
#include <cstring>
#include <strings.h>

namespace openosc::generator {
// A single FatFs leaf, never a path from settings.json. Keep it outside the frequently copied
// Preferences, but in the same settings document and its verified copies.
class AwgFilename {
public:
    static constexpr unsigned Capacity = 64;
    static bool supported(const char *name) {
        if (!name) return false;
        const size_t n = std::strlen(name);
        if (n <= 4 || n >= Capacity || strcasecmp(name + n - 4, ".csv")) return false;
        for (const char *p = name; *p; ++p)
            if (static_cast<unsigned char>(*p) < 32 || std::strchr("/\\:*?\"<>|", *p)) return false;
        return true;
    }
    void set(const char *name) {
        if (supported(name)) std::strcpy(value_, name);
        else value_[0] = 0;
    }
    const char *get() const { return value_; }
private:
    char value_[Capacity]{};
};
} // namespace openosc::generator
