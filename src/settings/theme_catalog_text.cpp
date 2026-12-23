// ThemeCatalog's names and theme text, without the file system (host tests link them alone).
#include "openosc/settings/theme_catalog.hpp"
#include <cctype>
#include <cstdio>
#include <cstring>

namespace openosc {
namespace {
int compare(const char *a, const char *b) { // Case-insensitive, as FAT names.
    for (;; ++a, ++b) {
        const int x = std::tolower(static_cast<unsigned char>(*a)), y = std::tolower(static_cast<unsigned char>(*b));
        if (x != y || !x) return x - y;
    }
}
bool ends(const char *name, const char *suffix) {
    const size_t n = std::strlen(name), m = std::strlen(suffix);
    return n >= m && !compare(name + n - m, suffix);
}
} // namespace
void ThemeCatalog::displayName(const char *name, bool folder, char *output, size_t capacity) {
    if (!capacity) return;
    const char *p = name;
    while (std::isdigit(static_cast<unsigned char>(*p))) ++p;
    if (p != name && *p == '_' && p[1]) name = p + 1; // "07_": the order, not the name.
    size_t n = std::strlen(name);
    if (!folder && ends(name, ".json")) n -= 5;
    size_t k = 0;
    for (size_t i = 0; i < n && k + 1 < capacity; ++i) output[k++] = name[i] == '_' ? ' ' : name[i];
    output[k] = 0;
}
bool ThemeCatalog::themeFile(const char *name) {
    if (!ends(name, ".json") || std::strlen(name) <= 5) return false;
    return compare(name, "theme.json") && std::strncmp(name, "theme.", 6) && std::strncmp(name, "THEME.", 6);
}
uint32_t ThemeCatalog::hash(const ThemeColors &colors) {
    uint32_t h = 2166136261u; // FNV-1a.
    for (const uint32_t v : colors.values)
        for (unsigned b = 0; b < 3; ++b) { h ^= (v >> (8 * b)) & 255; h *= 16777619u; }
    return h;
}
size_t ThemeCatalog::encode(const ThemeColors &colors, LayoutPreset layout, char *output, size_t capacity) {
    static constexpr const char *layouts[] = {"cards", "compact", "legacy"};
    int n = std::snprintf(output, capacity, "{\n  \"schema\": 1,\n  \"palette_revision\": 1,\n  \"layout\": \"%s\",\n  \"colors\": {\n",
                          layouts[unsigned(layout) < 3 ? unsigned(layout) : 0]);
    for (unsigned i = 0; i < ThemeColors::Count && n > 0 && size_t(n) < capacity; ++i)
        n += std::snprintf(output + n, capacity - n, "    \"%s\": \"#%06lX\"%s\n", ThemeColors::name(i),
                           static_cast<unsigned long>(colors.values[i] & 0xffffff), i + 1 < ThemeColors::Count ? "," : "");
    if (n > 0 && size_t(n) < capacity) n += std::snprintf(output + n, capacity - n, "  }\n}\n");
    return n > 0 && size_t(n) < capacity ? size_t(n) : 0;
}
void ThemeCatalog::add(const Entry &entry) {
    ++found_;
    if (!entries_) { truncated_ = true; return; }
    unsigned at = count_;
    while (at && compare(entry.name, entries_[at - 1].name) < 0) --at;
    if (at == Capacity) { truncated_ = true; return; }
    if (count_ == Capacity) { truncated_ = true; --count_; }
    for (unsigned k = count_; k > at; --k) entries_[k] = entries_[k - 1];
    entries_[at] = entry;
    ++count_;
}
void ThemeCatalog::remove(unsigned i) {
    if (i >= count_) return;
    for (unsigned k = i; k + 1 < count_; ++k) entries_[k] = entries_[k + 1];
    --count_;
    if (checked_ > i) --checked_;
}
} // namespace openosc
