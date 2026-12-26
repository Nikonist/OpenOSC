#include "openosc/i18n/text.hpp"
#include "openosc/i18n/utf8.hpp"
#include <cstring>

namespace openosc::i18n {
namespace {
uint8_t current = English;
uint32_t changes = 0;
#if defined(OPENOSC_TEXT_DIAGNOSTICS)
unsigned shortened = 0;
Truncation recent[TruncationCapacity];
#endif
bool note(bool whole, const char *pattern, size_t capacity) {
#if defined(OPENOSC_TEXT_DIAGNOSTICS)
    if (!whole && shortened < TruncationCapacity) recent[shortened] = {pattern, capacity};
    if (!whole) ++shortened;
#else
    (void)pattern; (void)capacity;
#endif
    return whole;
}
char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; }
bool same(const char *a, const char *b) {
    for (; *a && *b; ++a, ++b) if (lower(*a) != lower(*b)) return false;
    return !*a && !*b;
}
const Catalog &catalog(uint8_t index) { return Catalogs[index < CatalogCount ? index : English]; }
uint32_t offsetAt(const Catalog &c, const void *table, unsigned index) {
    return c.offsetBytes == 2 ? static_cast<const uint16_t *>(table)[index] : static_cast<const uint32_t *>(table)[index];
}
static_assert(LanguageCount >= 1);
} // namespace

unsigned languageCount() { return CatalogCount; }
uint8_t language() { return current; }
bool select(uint8_t index) {
    if (index >= CatalogCount) return false;
    if (index != current) { current = index; ++changes; }
    return true;
}
uint8_t find(const char *code) {
    if (code)
        for (unsigned i = 0; i < CatalogCount; ++i)
            if (same(code, Catalogs[i].code)) return uint8_t(i);
    return English;
}
bool known(const char *code) {
    if (!code) return false;
    for (unsigned i = 0; i < CatalogCount; ++i) if (same(code, Catalogs[i].code)) return true;
    return false;
}
const char *code(uint8_t index) { return catalog(index).code; }
const char *nativeName(uint8_t index) { return catalog(index).name; }
uint32_t revision() { return changes; }

const char *tr(uint8_t language, TextId id, Variant variant) {
    if (id >= TextId::Count) return "";
    const auto *c = &catalog(language);
    // Two passes at most: a language's text, or the English text its offset names.
    for (;;) {
        uint32_t offset = offsetAt(*c, c->entries, unsigned(id));
        const uint32_t row = alternateRow(offset, c->offsetBytes);
        if (row < c->alternateCount) {
            const bool shortIsCompact = variant == Variant::Compact && row >= c->compactCount;
            offset = offsetAt(*c, c->alternates, row + unsigned(shortIsCompact ? Variant::Short : variant));
        }
        const int english = englishVariant(offset, c->offsetBytes);
        if (english < 0) return offset < c->textBytes ? c->text + offset : "";
        if (c == &Catalogs[English]) return ""; // English names no other text (scripts/i18n.py).
        c = &Catalogs[English];
        variant = Variant(english);
    }
}
const char *tr(TextId id, Variant variant) { return tr(current, id, variant); }

bool expand(char *output, size_t capacity, const char *pattern, const char *const *arguments, unsigned count) {
    if (!capacity) return note(false, pattern, capacity);
    size_t used = 0;
    output[0] = 0;
    bool whole = true;
    // Up to the first piece that does not fit whole: what is kept is always a prefix of the text
    // (never a later number without the words before it).
    for (const char *p = pattern; *p && whole;) {
        const char *literal = p;
        while (*p && *p != '{' && *p != '}') ++p;
        if (p > literal) whole = utf8::append(output, capacity, used, literal, size_t(p - literal));
        if (!*p || !whole) break;
        if ((p[0] == '{' && p[1] == '{') || (p[0] == '}' && p[1] == '}')) {
            whole = utf8::append(output, capacity, used, p, 1);
            p += 2;
        } else if (p[0] == '{' && p[1] >= '0' && p[1] <= '9' && p[2] == '}') {
            const unsigned index = unsigned(p[1] - '0');
            const char *argument = index < count && arguments[index] ? arguments[index] : "";
            whole = utf8::append(output, capacity, used, argument, std::strlen(argument));
            p += 3;
        } else { // Not a placeholder (scripts/i18n.py rejects these): kept as it is.
            whole = utf8::append(output, capacity, used, p, 1);
            ++p;
        }
    }
    return note(whole, pattern, capacity);
}
bool copy(char *output, size_t capacity, TextId id, Variant variant) {
    return note(utf8::copy(output, capacity, tr(id, variant)), tr(id, variant), capacity);
}
#if defined(OPENOSC_TEXT_DIAGNOSTICS)
unsigned truncations() { return shortened; }
Truncation truncation(unsigned index) { return index < shortened && index < TruncationCapacity ? recent[index] : Truncation{}; }
void resetTruncations() { shortened = 0; }
#endif
} // namespace openosc::i18n
