#pragma once
#include <cstddef>
#include <cstdint>
#include "openosc/generator/waveform.hpp"
#include "openosc/i18n/text.hpp"

namespace openosc::ui {
// What a row is, so that one navigator and one renderer serve every menu (PropertyNavigator):
// Choice: one of options() named values, picked in a list; Toggle: Off/On; Number: stepped with
// adjust(); Action: does something (or asks first); Page: opens a child list; Info: shows a value.
enum class PropertyKind : uint8_t { Choice, Toggle, Number, Action, Page, Info };
class PropertyList {
public:
    virtual ~PropertyList() = default;
    virtual const char *title() const = 0;
    // The F1..F4 card (0..3) the panel belongs to and highlights while open; -1: the screen's default.
    virtual int softKey() const { return -1; }
    virtual const char *notice() const { return nullptr; }
    // Two related settings share the top line above their dependent rows.
    virtual bool pairedHeader() const { return false; }
    virtual const generator::Settings *preview() const { return nullptr; }
    // Resolve a highlighted choice for the picture only. The applied setting stays in force until MENU.
    virtual void previewChoice(unsigned, unsigned, generator::Settings &) const {}
    // With an Arbitrary preview: the loaded waveform's codes (null: none), their count and revision.
    virtual const uint16_t *previewSamples(unsigned &points, uint32_t &revision) const { points = 0; revision = 0; return nullptr; }
    virtual unsigned count() const = 0;
    // A thin line above the row, grouping the rows below it (not a row: the cursor never stops on it).
    virtual bool separatorAbove(unsigned) const { return false; }
    virtual PropertyKind kind(unsigned row) const = 0;
    // The row's name: a localized text (whose shorter versions MenuRow may take), or Count when the
    // list builds it at run time in name(). By default name() writes nameId()'s text.
    virtual TextId nameId(unsigned) const { return TextId::Count; }
    virtual void name(unsigned row, char *output, size_t capacity) const;
    // The row's current (draft) value; empty for actions and pages.
    virtual void value(unsigned row, char *output, size_t capacity) const;
    // Choice: how many options, which one is current, their names. Toggle: two, Off and On.
    virtual unsigned options(unsigned row) const { return kind(row) == PropertyKind::Toggle ? 2 : 0; }
    virtual unsigned option(unsigned) const { return 0; }
    virtual void optionName(unsigned row, unsigned index, char *output, size_t capacity) const;
    // Makes option `index` current; false when the list refuses it (notice() says why). By
    // default by stepping adjust() towards it.
    virtual bool choose(unsigned row, unsigned index);
    // Left (Settings > Display > Left key in menus: Step) from the first option goes to the last: a
    // list of peers such as Display's View, which Right already wraps. False: it stops there.
    virtual bool wrapsBack(unsigned) const { return false; }
    // Number (and the default choose): one step up or down; Up/Down step coarseStep() at a time
    // (Left/Right always 1). Default 1: Up/Down and Left/Right alike.
    virtual void adjust(unsigned, int) {}
    virtual int coarseStep(unsigned) const { return 1; }
    // Colour samples (ColorSwatch): option `index` of `row` is a colour, its 0xRRGGBB (Default: the
    // inherited colour when it is known); the row's value is a colour (a colour choice, the R/G/B
    // numbers: the colour they make). False, the default: no sample, the row is drawn as before.
    virtual bool optionSwatch(unsigned, unsigned, uint32_t &) const { return false; }
    virtual bool valueSwatch(unsigned, uint32_t &) const { return false; }
    // Number: its value, and setting it back to one it had (cancel); the slider range where it has one.
    virtual int32_t number(unsigned) const { return 0; }
    virtual void setNumber(unsigned, int32_t) {}
    virtual bool range(unsigned, int32_t &, int32_t &) const { return false; }
    // A Number edit finished with MENU changed the field (Changed, else nothing to commit): by
    // default its number differs from the one it began with.
    virtual bool edited(unsigned row, int32_t saved) const { return number(row) != saved; }
    // A Number edit begins, and is cancelled (F4, MODE): by default the number it began with is set
    // back; a list whose steps change other values too (GEN: frequency, level, codes) keeps all of
    // them at beginEdit and restores them at cancelEdit.
    virtual void beginEdit(unsigned) {}
    virtual void cancelEdit(unsigned row, int32_t saved) { setNumber(row, saved); }
};
} // namespace openosc::ui
