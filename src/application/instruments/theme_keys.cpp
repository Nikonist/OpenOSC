#include "openosc/application/controller.hpp"
#include "openosc/application/pending_saves.hpp"
#include "openosc/application/theme_browser.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/platform/watchdog.hpp"
#include "openosc/settings/json_workspace.hpp"
#include "openosc/storage/open_readers.hpp"
#include "openosc/ui/editors/theme_list.hpp"
#include <climits>
#include <new>

// Settings > Display > Appearance > Theme, made by Nikonist: the list opens on the theme in force; each row
// the frame moves to is shown at once (themePreview_, the view rebuilt), a file that is not a theme is said
// and changes nothing. F4 (or MENU on a theme) keeps what is shown: its colours go into the theme in force
// and to theme.json with the next shutdown, the Scope's plot settings and the layout staying. F3, Left,
// MODE, a MENU hold, Remote and a shutdown leave the theme in force as it was.
namespace openosc {
unsigned ApplicationController::activeThemeRow() const {
    if (prefs_.useBuiltinTheme()) return ui::ThemeList::Builtin;
    const auto &catalog = themeBrowser_->catalog;
    const unsigned found = catalog.find(ThemeColors::of(themes_.theme()));
    return found < catalog.count() ? ui::ThemeList::First + found : UINT_MAX;
}
void ApplicationController::showThemes() {
    const auto &browser = *themeBrowser_;
    if (browser.loading) view_.themesLoading(tr(TextId::PageTheme), browser.catalog.checked(), browser.catalog.count());
    else view_.properties(ui::ThemeList(browser.catalog, activeThemeRow()), navigator_);
}
// The names first, then the themes read under a gauge (serviceThemes), then the list.
void ApplicationController::openThemes(uint32_t now) {
    if (!themeBrowser_) {
        void *memory = lv_malloc(sizeof(ThemeBrowser));
        if (!memory) { view_.notify(Tooltip::Critical, tr(TextId::MsgNotEnoughMemoryForTheFileList), now); return; }
        themeBrowser_ = new (memory) ThemeBrowser;
    }
    auto &browser = *themeBrowser_;
    state_.settingsOpen = false;
    panel_ = Panel::Themes;
    if (!browser.catalog.list()) view_.notify(Tooltip::Unavailable, tr(TextId::CsvStorageNotAvailable), now);
    browser.loading = browser.catalog.count() != 0;
    if (browser.loading) showThemes();
    else listThemes(now);
}
// The browser closed, the theme in force shown again; its room goes back to the GUI heap.
void ApplicationController::closeThemes() {
    if (!themeBrowser_) return;
    const Theme *shown = &activeTheme();
    themePreview_ = nullptr;
    if (&activeTheme() != shown) rebuildView(); // Also when kept: the view drew from the browser's copy.
    themeBrowser_->~ThemeBrowser();
    lv_free(themeBrowser_);
    themeBrowser_ = nullptr;
}
void ApplicationController::leaveThemes() {
    closeThemes();
    returnToSettings();
}
// About 40 ms of reading per pass, so that the gauge moves and the keys answer.
void ApplicationController::serviceThemes(uint32_t now) {
    if (!themeBrowser_) return;
    if (panel_ != Panel::Themes) {
        if (panel_ == Panel::Confirmation && confirmationThemes_) return; // Its answer comes back to the list.
        closeThemes(); // Left by MODE, a MENU hold, Remote or any other path.
        if (state_.settingsOpen) showSettings();
        return;
    }
    // A theme file is read only while no other JSON file is, and never once a shutdown runs.
    if (!themeBrowser_->loading || !JsonWorkspace::idle() || shutdownSequence_.active()) return;
    auto &catalog = themeBrowser_->catalog;
    const uint32_t start = HAL_GetTick();
    while (catalog.checkNext() && HAL_GetTick() - start < 40) {}
    if (catalog.checked() < catalog.count()) showThemes();
    else listThemes(now);
}
void ApplicationController::listThemes(uint32_t now) {
    auto &browser = *themeBrowser_;
    browser.loading = false;
    const unsigned active = activeThemeRow();
    const ui::ThemeList list(browser.catalog, active);
    openPanel(Panel::Themes, list, active < list.count() ? active : ui::ThemeList::Builtin);
    if (browser.catalog.truncated()) { // More than ThemeCatalog::Capacity: the first ones by name are listed.
        char text[96];
        i18n::format<TextId::MsgThemesTruncated>(text, sizeof text, i18n::Integer(long(browser.catalog.count())), i18n::Integer(long(browser.catalog.found())));
        view_.notify(Tooltip::Unavailable, text, now);
    }
}
// The Built-in row or a theme's shown; false: the theme cannot be shown (said), the screen stays.
bool ApplicationController::previewTheme(unsigned row, uint32_t now) {
    auto &browser = *themeBrowser_;
    const bool builtin = &activeTheme() == &Theme::builtin();
    if (row == ui::ThemeList::Builtin) {
        if (builtin) return true;
        themePreview_ = &Theme::builtin();
    } else {
        const unsigned index = ui::ThemeList::index(row);
        const bool valid = browser.catalog.entry(index).valid;
        ThemeColors colors;
        if (!valid || !browser.catalog.read(index, colors)) {
            view_.notify(Tooltip::Unavailable, tr(valid ? TextId::MsgCannotReadThemeJson : TextId::MsgNotATheme), now);
            return false;
        }
        if (!builtin && colors == ThemeColors::of(activeTheme())) return true;
        browser.preview = themes_.theme();
        colors.applyTo(browser.preview);
        themePreview_ = &browser.preview;
    }
    rebuildView();
    return true;
}
void ApplicationController::keepTheme(uint32_t now) {
    const bool builtin = &activeTheme() == &Theme::builtin();
    const auto colors = ThemeColors::of(activeTheme());
    const bool recolored = !builtin && colors != ThemeColors::of(themes_.theme());
    const bool switched = builtin != prefs_.useBuiltinTheme();
    if (recolored && !themes_.useColors(colors)) {
        leaveThemes();
        view_.notify(Tooltip::Critical, themes_.error(), now);
        return;
    }
    if (recolored) saves_.plotChanged(); // theme.json, written by the shutdown with the plot settings.
    if (switched) {
        prefs_.theme = builtin ? Preferences::ThemeMode::Builtin : Preferences::ThemeMode::Custom;
        changed(now);
    }
    leaveThemes();
    if (recolored || switched) view_.notify(Tooltip::Done, tr(TextId::MsgThemeApplied), now);
}
// Scope colors > Save colors as new theme: the Scope's colours in force (the theme's under the Scope
// colours chosen there), as /openosc/UI/My_theme_<n>/theme.json.
void ApplicationController::saveThemeColors(uint32_t now) {
    const auto &shown = view_.scopeTheme();
    char name[ThemeCatalog::NameBytes];
    stalls_.mark(StallLog::Theme);
    const bool saved = ThemeCatalog::create(ThemeColors::of(shown), shown.layout, name, sizeof name);
    Watchdog::progress();
    if (!saved) { view_.notify(Tooltip::Critical, tr(TextId::MsgCannotSaveTheme), now); return; }
    char shownName[ThemeCatalog::NameBytes], notice[96];
    ThemeCatalog::displayName(name, true, shownName, sizeof shownName);
    i18n::format<TextId::MsgThemeSavedAs>(notice, sizeof notice, shownName);
    view_.notify(Tooltip::Done, notice, now);
}
// Reload theme JSON: theme.json read again and in force; the list stays open on it.
void ApplicationController::reloadThemeFile(uint32_t now) {
    if (!themes_.reload()) { view_.notify(Tooltip::Critical, themes_.error(), now); return; }
    const bool discarded = saves_.themePending();
    saves_.dropTheme();
    prefs_.theme = Preferences::ThemeMode::Custom;
    changed(now);
    themePreview_ = nullptr;
    buildView();
    const char *notice = ThemeNotice::text(themes_);
    view_.notify(notice ? Tooltip::Critical : discarded ? Tooltip::Advisory : Tooltip::Done, // A notice: a repaired theme.
                 notice ? notice : discarded ? tr(TextId::MsgThemeLoadedPlotChangesDiscarded) : tr(TextId::MsgThemeLoaded), now);
}
// F1: "Delete <theme>?" (Cancel first); the answer comes back to the list on that row.
void ApplicationController::askDeleteTheme() {
    const auto &catalog = themeBrowser_->catalog;
    const ui::ThemeList list(catalog, UINT_MAX);
    if (!list.theme(navigator_.row())) return;
    const auto &e = catalog.entry(list.index(navigator_.row()));
    ThemeCatalog::displayName(e.name, e.folder, confirmationText_, sizeof confirmationText_);
    confirmOperation(ui::Confirmation(tr(TextId::ThemeDeleteTitle), tr(TextId::MsgDelete), confirmationText_),
                     &ApplicationController::deleteTheme);
}
void ApplicationController::deleteTheme(uint32_t now) {
    auto &browser = *themeBrowser_;
    const bool open = storage::openReaders != 0; // FatFs does not lock: MMEM:DATA? may read it.
    const bool done = !open && browser.catalog.erase(ui::ThemeList::index(browser.row));
    Watchdog::progress();
    if (browser.row > browser.catalog.count()) browser.row = browser.catalog.count(); // The last theme, or Built-in when none is left.
    leaveConfirmation(now); // Back on the list, on the row after it,
    if (done) previewTheme(browser.row, now); // which is shown as moving there would.
    showThemes();
    view_.notify(done ? Tooltip::Done : Tooltip::Critical, // Last: a rebuilt view has no notice.
                 tr(done ? TextId::MsgThemeDeleted : open ? TextId::MsgAFileIsOpenOverUsb : TextId::MsgCannotDeleteTheme), now);
}
void ApplicationController::themeKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    if (keys & Keypad::F3) { leaveThemes(); return; }
    if (themeBrowser_->loading) { // Nothing shown yet: F4 leaves too.
        if (keys & Keypad::F4) leaveThemes();
        return;
    }
    if (keys & Keypad::F1) { askDeleteTheme(); return; }
    using Outcome = ui::PropertyNavigator::Outcome;
    const unsigned before = navigator_.row();
    ui::ThemeList list(themeBrowser_->catalog, UINT_MAX);
    const auto outcome = navigator_.keys(keys, list);
    const unsigned row = navigator_.row();
    if (outcome == Outcome::Back) { // F4; Left goes back as F3 does.
        if (keys & Keypad::F4) keepTheme(now);
        else leaveThemes();
        return;
    }
    if (outcome == Outcome::Activate && row == list.reloadRow()) reloadThemeFile(now);
    else if (outcome == Outcome::Activate) { if (previewTheme(row, now)) { keepTheme(now); return; } }
    else if (row != before && row != list.reloadRow()) previewTheme(row, now);
    showThemes();
}
} // namespace openosc
