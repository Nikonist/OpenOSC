#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace openosc::plot {
// The FFT waterfall's history (GitHub #571): one row of colour levels per FFT, frequency across and
// time down. New rows sweep from the top and wrap. Existing rows remain in place. The history is a
// view over borrowed bytes that the view owns exclusively. The Scope view lends the persistence
// bitmap, whose trails are unused in this view. All-zero bytes are an empty history, so a cleared
// bitmap clears the waterfall too. Rows store levels only. Frequency and time come from the record
// that made each row, and the history clears when the frequency axis changes.
class WaterfallHistory {
public:
    static constexpr unsigned Levels = 64;
    // The axis strip below the rows: the frequency labels and division ticks.
    static constexpr unsigned StripHeight = 16;
    // The record and frequency axis of a row. A new record adds a row. Another axis clears the rows.
    struct Key {
        uint64_t timestampUs = 0;
        uint32_t sequence = 0, bins = 0;
        double binHz = 0;
    };
    // The rows changed since the last take(): `rows` from `first` (wrapping) plus the sweep marker
    // after them. `whole`: anything else changed, so the whole plot needs a repaint.
    struct Change {
        bool whole = false;
        uint16_t first = 0, rows = 0;
    };
    WaterfallHistory(uint8_t *bytes, size_t size);
    // The rows a plot `height` rows high shows: the strip takes its bottom when there is room.
    static constexpr unsigned rows(unsigned height) { return height >= 3 * StripHeight ? height - StripHeight : height; }
    // A level 0..Levels-1 from 0 (the scale's bottom) to 1 (its top), clamped.
    static uint8_t level(float normalized);
    unsigned width() const;
    unsigned height() const; // The rows it keeps: those asked for, or fewer when the bytes do not hold them.
    unsigned count() const;  // Rows written, at most height(): rows 0..count()-1.
    unsigned head() const;   // The row the next record writes: the sweep marker's row.
    bool empty() const { return !count(); }
    Key key() const; // The newest row's record and axis.
    // Whether `key` adds a row: its record differs from the newest row's, its axis or the geometry
    // differs, or the history is empty.
    bool wants(const Key &key, unsigned width, unsigned height) const;
    // The row to fill with `width` levels for `key`. A different geometry or axis clears the rows
    // first. Returns null when no row fits.
    uint8_t *append(const Key &key, unsigned width, unsigned height);
    const uint8_t *row(unsigned y) const; // Null for a row not written.
    void clear();
    // The rows start again from the top, their bytes kept: a row not written again keeps its levels (the
    // Video view's other field, woven in).
    void rewind();
    void redraw(); // The next take() asks for the whole plot (labels or the scale changed).
    Change take();

private:
    struct Header {
        double binHz;
        uint64_t timestampUs;
        uint32_t sequence, bins;
        uint16_t width, height, count, head, pendingFirst, pendingRows;
        uint8_t whole, reserved[3];
    };
    template <typename T> T read(size_t offset) const {
        T value{};
        if (header_) std::memcpy(&value, header_ + offset, sizeof value);
        return value;
    }
    unsigned fit(unsigned width, unsigned height) const; // The rows the bytes hold, at most `height`.
    uint8_t *bytes_;
    // The persistence bitmap contains uint32_t objects. Keep the header as bytes there and
    // copy its fields to values of the proper type, without requiring extra alignment.
    uint8_t *header_;
};
namespace detail {
constexpr uint16_t rgb565(uint32_t rgb) {
    return uint16_t(((rgb >> 8) & 0xf800) | ((rgb >> 5) & 0x07e0) | ((rgb >> 3) & 0x001f));
}
constexpr std::array<uint16_t, WaterfallHistory::Levels> waterfallPalette() {
    constexpr uint32_t stops[] = {0x000000, 0x1d4ed8, 0x06b6d4, 0x22c55e, 0xfacc15, 0xef4444, 0xffffff};
    constexpr unsigned segments = sizeof stops / sizeof *stops - 1, last = WaterfallHistory::Levels - 1;
    std::array<uint16_t, WaterfallHistory::Levels> colors{};
    for (unsigned level = 0; level <= last; ++level) {
        const unsigned position = level * segments, segment = position / last < segments ? position / last : segments - 1;
        const unsigned t = position - segment * last; // 0..last within the segment.
        uint32_t rgb = 0;
        for (unsigned shift = 0; shift < 24; shift += 8) {
            const int a = int((stops[segment] >> shift) & 255), b = int((stops[segment + 1] >> shift) & 255);
            rgb |= uint32_t(a + (b - a) * int(t) / int(last)) << shift;
        }
        colors[level] = rgb565(rgb);
    }
    return colors;
}
constexpr std::array<uint16_t, WaterfallHistory::Levels> grayPalette() {
    std::array<uint16_t, WaterfallHistory::Levels> colors{};
    for (unsigned level = 0; level < WaterfallHistory::Levels; ++level) {
        const uint32_t v = level * 255 / (WaterfallHistory::Levels - 1);
        colors[level] = rgb565(v << 16 | v << 8 | v);
    }
    return colors;
}
// Decoded colour video, two pixels in two bytes as 4:2:2 (VideoColour): each pixel's brightness in the
// top 5 bits, the pair's U in the first byte's low 3 bits and its V in the second's. The table gives the
// RGB565 colour of brightness << 6 | U << 3 | V.
struct VideoColour {
    static constexpr unsigned LumaLevels = 32, ChromaCodes = 7; // Code 3 is no colour; code 7 is not used.
    // A colour difference's value: finer near none, (code - 3)^2 / 9 of 0.45 either side.
    static constexpr float chroma(unsigned code) {
        const int q = int(code < ChromaCodes ? code : 3) - 3;
        return (q < 0 ? -1.F : 1.F) * float(q * q) / 9.F * .45F;
    }
};
constexpr std::array<uint16_t, 2048> videoColourPalette() {
    std::array<uint16_t, 2048> colors{};
    for (unsigned i = 0; i < 2048; ++i) {
        const float y = float(i >> 6) / float(VideoColour::LumaLevels - 1), u = VideoColour::chroma((i >> 3) & 7), v = VideoColour::chroma(i & 7);
        const float rgb[3] = {y + 1.140F * v, y - .395F * u - .581F * v, y + 2.032F * u};
        uint32_t packed = 0;
        for (unsigned k = 0; k < 3; ++k) {
            const float c = rgb[k] < 0 ? 0.F : rgb[k] > 1 ? 1.F : rgb[k];
            packed = packed << 8 | uint32_t(c * 255 + .5F);
        }
        colors[i] = rgb565(packed);
    }
    return colors;
}
} // namespace detail
// The Map's decoded colour video lines: two bytes a pixel pair (VideoColour).
inline constexpr auto VideoColourPalette = detail::videoColourPalette();
using VideoColour = detail::VideoColour;
// The Map's video lines (docs/SCOPE_MAP.md): black to white, as a monochrome television shows them.
inline constexpr auto GrayPalette = detail::grayPalette();
// The waterfall's colours as RGB565, level 0 (the scale's bottom) to Levels-1: black, blue, cyan,
// green, yellow, red, white, in equal steps.
inline constexpr auto WaterfallPalette = detail::waterfallPalette();
static_assert(WaterfallPalette[0] == 0 && WaterfallPalette[WaterfallHistory::Levels - 1] == 0xffff,
              "The waterfall palette runs from black to white");
} // namespace openosc::plot
