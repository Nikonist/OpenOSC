#include "openosc/application/controller.hpp"
#include "openosc/application/pending_saves.hpp"
#include "openosc/settings/theme_catalog.hpp"
#include "openosc/ui/editors/theme_list.hpp"
#include "openosc/i18n/text.hpp"
#include <climits>
#include <new>
#include <cstring>

namespace openosc {
// Settings > Display > Appearance > Theme. The list opens on the theme in force; each row the frame
// moves to is shown at once (its colours in memory, the view rebuilt), a file that is not a theme is
// said and changes nothing. F4 (or MENU on a theme) keeps what is shown: its colours written to
// theme.json, the Scope's plot settings and layout staying; Built-in as the built-in theme does. F3
// puts back the theme in force when the list opened.
unsigned ApplicationController::activeThemeRow() const {
    if (prefs_.useBuiltinTheme()) return ui::ThemeList::Builtin;
    const auto &catalog = themeCatalog();
    const unsigned found = catalog.find(ThemeColors::of(themes_.theme()));
    return found < catalog.count() ? ui::ThemeList::First + found : UINT_MAX;
}
void ApplicationController::showThemes() {
    view_.properties(ui::ThemeList(themeCatalog(), activeThemeRow()), navigator_);
}
// The names first, then one theme read per main loop pass under a gauge (serviceThemes), then the list.
void ApplicationController::openThemes(uint32_t now) {
    auto &catalog = themeCatalog();
    if (!themeStorage_) { // The list's room, from the GUI heap while the browser is open.
        void *memory = lv_malloc(ThemeCatalog::StorageBytes);
        if (!memory) { view_.notify(Tooltip::Critical, tr(TextId::MsgNotEnoughMemoryForTheSessionList), now); return; }
        themeStorage_ = new (memory) ThemeCatalog::Entry[ThemeCatalog::Capacity];
        catalog.storage(themeStorage_);
    }
    state_.settingsOpen = false;
    themeSession_ = {ThemeColors::of(themes_.theme()), prefs_.theme};
    const bool listed = catalog.list();
    if (!listed) view_.notify(Tooltip::Unavailable, tr(TextId::CsvStorageNotAvailable), now);
    if (!catalog.count()) { listThemes(now); return; }
    panel_ = Panel::Themes;
    themesLoading_ = true;
    showThemesLoading();
}
void ApplicationController::showThemesLoading() {
    const auto &catalog = themeCatalog();
    view_.themesLoading(tr(TextId::PageTheme), catalog.checked(), catalog.count());
}
// About 40 ms of reading per pass, so that the gauge moves and the keys answer.
void ApplicationController::serviceThemes(uint32_t now) {
    if (!themesLoading_) {
        // The browser closed (its delete confirmation keeps it): the list's room goes back to the GUI heap.
        auto &catalog = themeCatalog();
        if (themeStorage_ && panel_ != Panel::Themes && !(panel_ == Panel::Confirmation && confirmationThemes_)) {
            catalog.storage(nullptr);
            lv_free(themeStorage_);
            themeStorage_ = nullptr;
        }
        return;
    }
    if (panel_ != Panel::Themes) { themesLoading_ = false; return; } // Left (MODE): nothing shown, nothing kept.
    auto &catalog = themeCatalog();
    const uint32_t start = HAL_GetTick();
    bool more = true;
    while ((more = catalog.checkNext()) && HAL_GetTick() - start < 40) {}
    if (more || catalog.checked() < catalog.count()) { showThemesLoading(); return; }
    listThemes(now);
}
void ApplicationController::listThemes(uint32_t now) {
    themesLoading_ = false;
    const auto &catalog = themeCatalog();
    const unsigned active = activeThemeRow();
    const ui::ThemeList list(catalog, active);
    openPanel(Panel::Themes, list, active < list.count() ? active : ui::ThemeList::Builtin);
    if (catalog.truncated()) { // More than ThemeCatalog::Capacity: the first ones by name are listed.
        char text[96];
        i18n::format<TextId::MsgThemesTruncated>(text, sizeof text, i18n::Integer(long(catalog.count())), i18n::Integer(long(catalog.found())));
        view_.notify(Tooltip::Unavailable, text, now);
    }
}
void ApplicationController::previewTheme(unsigned row, uint32_t now) {
    const auto &catalog = themeCatalog();
    const ui::ThemeList list(catalog, UINT_MAX);
    if (row == ui::ThemeList::Builtin) {
        if (prefs_.useBuiltinTheme()) return;
        themes_.previewColors(themeSession_.colors); // The file's colours, under the built-in ones.
        prefs_.theme = Preferences::ThemeMode::Builtin;
    } else if (list.theme(row)) {
        ThemeColors colors;
        if (!catalog.entry(list.index(row)).valid || !catalog.read(list.index(row), colors)) {
            view_.notify(Tooltip::Unavailable, tr(TextId::MsgNotATheme), now);
            return;
        }
        if (!prefs_.useBuiltinTheme() && colors == ThemeColors::of(themes_.theme())) return;
        themes_.previewColors(colors);
        prefs_.theme = Preferences::ThemeMode::Custom;
    } else return; // Save colors, Reload theme JSON: nothing to show.
    rebuildView();
}
void ApplicationController::cancelThemes() {
    const bool changed = prefs_.theme != themeSession_.mode || ThemeColors::of(themes_.theme()) != themeSession_.colors;
    themes_.previewColors(themeSession_.colors);
    prefs_.theme = themeSession_.mode;
    if (changed) rebuildView();
    returnToSettings();
}
void ApplicationController::keepTheme(uint32_t now) {
    const auto colors = ThemeColors::of(themes_.theme());
    if (prefs_.useBuiltinTheme()) { // Built-in: theme.json as it was, the built-in colours in force.
        themes_.previewColors(themeSession_.colors);
        if (themeSession_.mode == Preferences::ThemeMode::Custom) changed(now);
        else prefs_.theme = themeSession_.mode; // Already built-in (or its defaults): as it was.
    } else if (themeSession_.mode != Preferences::ThemeMode::Custom || colors != themeSession_.colors) {
        auto options = view_.waveform().options();
        if (heldViewActive_) options.restoreHeldView(heldView_); // The view RUN restores, as every plot save.
        if (!themes_.saveColors(colors, options)) {
            view_.notify(Tooltip::Critical, themes_.error() ? themes_.error() : tr(TextId::MsgCannotSaveTheme), now);
            cancelThemes();
            return;
        }
        saves_.dropTheme(); // Written now, the plot settings with it.
        if (themeSession_.mode != Preferences::ThemeMode::Custom) changed(now);
        view_.notify(Tooltip::Done, tr(TextId::MsgThemeApplied), now);
    }
    returnToSettings();
}
// DMM appearance > Customize > Save colors as new theme: the display theme's colours in force, as
// /openosc/UI/My_theme_<n>/theme.json (the DMM's own look is not a theme's).
void ApplicationController::saveThemeColors(uint32_t now) {
    const auto &shown = activeTheme();
    char name[ThemeCatalog::NameBytes];
    if (!ThemeCatalog::create(ThemeColors::of(shown), shown.layout, name, sizeof name)) {
        view_.notify(Tooltip::Critical, tr(TextId::MsgCannotSaveTheme), now);
        return;
    }
    char shownName[ThemeCatalog::NameBytes], notice[96];
    ThemeCatalog::displayName(name, true, shownName, sizeof shownName);
    i18n::format<TextId::MsgThemeSavedAs>(notice, sizeof notice, shownName);
    view_.notify(Tooltip::Done, notice, now);
}
// Reload theme JSON (as before in Settings): theme.json read again and in force, as it was when the list opened.
void ApplicationController::reloadThemeFile(uint32_t now) {
    if (!themes_.reload()) { view_.notify(Tooltip::Critical, themes_.error(), now); return; }
    const bool discarded = saves_.themePending();
    saves_.dropTheme();
    prefs_.theme = Preferences::ThemeMode::Custom;
    changed(now);
    buildView();
    themeSession_ = {ThemeColors::of(themes_.theme()), prefs_.theme}; // F3 now puts back this one.
    const char *notice = ThemeNotice::text(themes_);
    view_.notify(notice ? Tooltip::Critical : discarded ? Tooltip::Advisory : Tooltip::Done, // A notice: a repaired theme.
                 notice ? notice : discarded ? tr(TextId::MsgThemeLoadedPlotChangesDiscarded) : tr(TextId::MsgThemeLoaded), now);
}
// F1: "Delete <theme>?" (Cancel first); the answer comes back to the list on that row.
void ApplicationController::askDeleteTheme() {
    const auto &catalog = themeCatalog();
    const ui::ThemeList list(catalog, UINT_MAX);
    const unsigned row = navigator_.row();
    if (!list.theme(row)) return;
    themeDeleteRow_ = row;
    const auto &e = catalog.entry(list.index(row));
    ThemeCatalog::displayName(e.name, e.folder, themeDeleteName_, sizeof themeDeleteName_);
    confirmOperation(ui::Confirmation(tr(TextId::ThemeDeleteTitle), tr(TextId::MsgDelete), themeDeleteName_),
                     &ApplicationController::deleteTheme);
}
void ApplicationController::deleteTheme(uint32_t now) {
    auto &catalog = themeCatalog();
    const ui::ThemeList list(catalog, UINT_MAX);
    const bool done = list.theme(themeDeleteRow_) && catalog.erase(list.index(themeDeleteRow_));
    view_.notify(done ? Tooltip::Done : Tooltip::Critical, tr(done ? TextId::MsgThemeDeleted : TextId::MsgCannotDeleteTheme), now);
    const ui::ThemeList after(catalog, UINT_MAX);
    if (themeDeleteRow_ >= after.reloadRow()) themeDeleteRow_ = after.reloadRow() > ui::ThemeList::First ? after.reloadRow() - 1 : ui::ThemeList::Builtin;
    leaveConfirmation(now); // Back on the list, on the row after it,
    previewTheme(themeDeleteRow_, now); // which is shown as moving there would (Built-in when none is left).
    showThemes();
}
void ApplicationController::themeKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    if (themesLoading_) { // Reading the themes: F4 (or F3) leaves, nothing shown yet.
        if (keys & (Keypad::F4 | Keypad::F3)) { themesLoading_ = false; returnToSettings(); }
        return;
    }
    if (keys & Keypad::F3) { cancelThemes(); return; }
    if (keys & Keypad::F1) { askDeleteTheme(); return; }
    using Outcome = ui::PropertyNavigator::Outcome;
    const unsigned before = navigator_.row();
    ui::ThemeList list(themeCatalog(), activeThemeRow());
    const auto outcome = navigator_.keys(keys, list);
    if (outcome == Outcome::Back) { keepTheme(now); return; }
    if (outcome == Outcome::Activate) {
        const unsigned row = navigator_.row();
        if (row == list.reloadRow()) reloadThemeFile(now);
        else { previewTheme(row, now); keepTheme(now); return; }
    } else if (navigator_.row() != before) previewTheme(navigator_.row(), now);
    showThemes();
}
} // namespace openosc
