#include "openosc/ui/components/property_rows.hpp"
#include "openosc/i18n/text.hpp"
#include <cstdio>

namespace openosc::ui {
void PropertyRows::draw(MenuContent &content, lv_obj_t *parent, const PropertyList &list, const PropertyNavigator &navigator,
                        const MenuPalette &palette) const {
    const unsigned start = first(navigator.row());
    for (unsigned i = start; i < list.count() && i < start + visible; ++i) {
        char name[96], current[96], value[104];
        list.name(i, name, sizeof name);
        list.value(i, current, sizeof current);
        const auto kind = list.kind(i);
        const bool editing = i == navigator.row() && navigator.mode() == PropertyNavigator::Mode::Number;
        std::snprintf(value, sizeof value, editing ? "< %s >" : "%s", kind == PropertyKind::Page && !current[0] ? ">" : current);
        int32_t minimum = 0, maximum = 0;
        uint32_t rgb = 0;
        const bool slider = kind == PropertyKind::Number && !editing && list.range(i, minimum, maximum);
        const bool swatch = list.valueSwatch(i, rgb); // Colour rows only.
        // What stands in the value's place, so that the name is fitted to the room left.
        const MenuRow::Trail trail{kind == PropertyKind::Toggle ? MenuRow::ToggleWidth : slider ? MenuRow::SliderWidth : 0, swatch, false};
        const TextId id = list.nameId(i);
        auto &row = content.nextRow();
        row.update(parent, top + int(i - start) * pitch, height, id != TextId::Count ? TextCandidates::of(id) : TextCandidates::of(name),
                   kind == PropertyKind::Toggle ? "" : value, i == navigator.row(), palette, MenuRow::X, 290, trail);
        if (kind == PropertyKind::Toggle) row.toggle(list.option(i));
        else if (slider) row.slider(unsigned(list.number(i) - minimum), 0, unsigned(maximum - minimum));
        if (swatch) row.valueSwatch(rgb);
        // Between this row and the one above it (none above the page's first row).
        if (i != start && list.separatorAbove(i))
            content.separator(parent, MenuRow::NameX, top + int(i - start) * pitch - (pitch - height) / 2 - 1, 290 - 2 * (MenuRow::NameX - MenuRow::X), palette.secondary);
    }
    // Another page follows: said under the last row, where the menu has room for it.
    const int below = top + int(visible) * pitch;
    if (start + visible < list.count() && below + 14 <= lv_obj_get_height(parent)) {
        auto *more = content.text(parent, tr(TextId::MoreBelow), MenuRow::NameX, below); // In line with the row names.
        lv_obj_set_size(more, 100, 14);
        lv_obj_set_style_text_color(more, lv_color_hex(palette.accent), 0);
    }
}
} // namespace openosc::ui
