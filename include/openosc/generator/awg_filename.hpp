#pragma once
#include <cstddef>
#include <cstring>
#include <strings.h>

namespace openosc::generator {
// A waveform file below /openosc/AWG as its path from there (GitHub #666): its folders and its name
// joined by '/' ("Sine.csv", "Sweeps/Log_8192Sps.csv"), at most Capacity - 1 (71) bytes in all, as
// the generator's 72-byte awg_file of #666 (1be74a37). A name
// from before folders is such a path. Never absolute, never a drive, a backslash, an empty, "." or
// ".." part: it cannot leave /openosc/AWG. Keep it outside the frequently copied Preferences, but
// in the same settings document and its verified copies.
class AwgFilename {
public:
    static constexpr unsigned Capacity = 72;
    // A folder's or a file's own name, `size` bytes: no separator, wildcard or control byte, nothing
    // FAT would strip (a trailing dot or space, so "." and ".." too).
    static bool part(const char *name, size_t size) {
        if (!size || name[size - 1] == '.' || name[size - 1] == ' ') return false;
        for (size_t i = 0; i < size; ++i)
            if (static_cast<unsigned char>(name[i]) < 32 || std::strchr("/\\:*?\"<>|", name[i])) return false;
        return true;
    }
    static bool supported(const char *path) {
        if (!path) return false;
        const size_t n = std::strlen(path);
        if (n >= Capacity || std::strlen(leaf(path)) <= 4 || strcasecmp(path + n - 4, ".csv")) return false;
        for (const char *start = path;;) {
            const char *slash = std::strchr(start, '/');
            if (!part(start, slash ? size_t(slash - start) : std::strlen(start))) return false;
            if (!slash) return true;
            start = slash + 1;
        }
    }
    // The file's own name: after the last '/'.
    static const char *leaf(const char *path) {
        const char *slash = std::strrchr(path, '/');
        return slash ? slash + 1 : path;
    }
    void set(const char *path) {
        if (supported(path)) std::strcpy(value_, path);
        else value_[0] = 0;
    }
    const char *get() const { return value_; }
private:
    char value_[Capacity]{};
};
} // namespace openosc::generator
