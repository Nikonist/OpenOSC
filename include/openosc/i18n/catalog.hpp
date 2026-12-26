#pragma once
#include "openosc/i18n/text_id.hpp"

namespace openosc::i18n {
// The generated tables (src/i18n/catalog.cpp, scripts/i18n.py), per language: its code, its own name,
// a blob of NUL-terminated UTF-8 texts and offsets in it (16 or 32 bits each). `entries` has the
// offset of every TextId whose variants are one text. A TextId whose variants differ has a row of
// offsets in `alternates`, and its entry names where the row starts (alternateRow). The rows of full,
// short and compact texts come first and take `compactCount` values; the rows after them have a full
// and a short text, which is the compact one too. A text may be the end of a longer one. The three
// highest offset values name English's full, short or compact text of the same TextId (englishVariant).
// Every table is constant: it stays in flash.
inline constexpr unsigned VariantCount = 3;
struct Catalog {
    const char *code, *name;
    const char *text;
    uint32_t textBytes;
    const void *entries, *alternates;
    uint16_t alternateCount, compactCount;
    uint8_t offsetBytes;
};
// How far a value of `offsetBytes` bytes is below the highest one. The values next to it are reserved.
constexpr uint32_t belowHighest(uint32_t offset, uint8_t offsetBytes) {
    return (offsetBytes == 2 ? 0xffffU : 0xffffffffU) - offset;
}
// The variant (0..VariantCount-1) of English's text an offset names, or -1.
constexpr int englishVariant(uint32_t offset, uint8_t offsetBytes) {
    const uint32_t variant = belowHighest(offset, offsetBytes);
    return variant < VariantCount ? int(variant) : -1;
}
// Where the row an entry names starts in `alternates`. Any other entry gives `alternateCount` or more.
constexpr uint32_t alternateRow(uint32_t entry, uint8_t offsetBytes) {
    return belowHighest(entry, offsetBytes) - VariantCount;
}
extern const Catalog Catalogs[];
extern const unsigned CatalogCount;
} // namespace openosc::i18n
