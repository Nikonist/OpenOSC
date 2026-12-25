#include "openosc/application/controller.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/platform/input.hpp"
#include "openosc/ui/editors/confirmation.hpp"
#include <cstdio>
#include <new>

// The saved QC logs (QC check > Log files), made by Nikonist: the files' list, one file's checks, delete
// one or all. The browser is allocated from the LVGL heap while the panel is open (serviceMeterQc frees it).
namespace openosc {
void ApplicationController::openQcFiles(uint32_t now) {
    if (!qcFiles_) {
        void *memory = lv_malloc(sizeof(QcFileBrowser));
        if (!memory) { view_.notify(Tooltip::Critical, tr(TextId::MsgNotEnoughMemoryForTheSessionList), now); return; }
        qcFiles_ = new (memory) QcFileBrowser(prefs_.meter.temperature.fahrenheit);
    }
    if (!qcFiles_->refresh() && qcFiles_->error()) view_.notify(Tooltip::Critical, qcFiles_->error(), now);
    panel_ = Panel::QcFiles;
    showQcFiles();
}
void ApplicationController::closeQcFiles(bool toPanel) {
    if (qcFiles_) {
        qcFiles_->~QcFileBrowser(); // Closes its file.
        lv_free(qcFiles_);
        qcFiles_ = nullptr;
    }
    confirmationQcFiles_ = false;
    if (toPanel) openMeterQc(qcFromHold_, qcEditor_.index(ui::MeterQcProperties::Row::Files));
}
void ApplicationController::showQcFiles() {
    if (!qcFiles_ || !uiReady_) return;
    view_.sessions(qcFiles_->list(), qcFiles_->viewing() ? qcFiles_->name() : tr(TextId::QcFilesTitle));
}
void ApplicationController::qcFilesKeys(const KeyEvents &events, uint32_t keys, uint32_t now) {
    if (!keys || !qcFiles_) return;
    auto &files = *qcFiles_;
    if (!files.viewing()) {
        if (keys & Keypad::F4) { closeQcFiles(true); return; }
        if ((keys & Keypad::F2) && files.count()) {
            confirmOperation(ui::Confirmation(tr(TextId::QcFilesTitle), tr(TextId::LogDeleteAll)), &ApplicationController::clearQcFiles);
            return;
        }
        if ((keys & Keypad::F3) && files.count()) {
            confirmOperation(ui::Confirmation(files.selectedName(), tr(TextId::MsgDelete)), &ApplicationController::deleteQcFile);
            return;
        }
        if (keys & (Keypad::Up | Keypad::Down)) { files.move(keys & Keypad::Down ? 1 : -1); showQcFiles(); return; }
        if ((keys & Keypad::F1) && files.count()) { openQcFileStatistics(now); return; } // The selected log's statistics.
        if ((keys & (Keypad::Menu | Keypad::Right)) && files.count()) {
            if (!files.open()) view_.notify(Tooltip::Critical, files.error() ? files.error() : tr(TextId::MsgCannotOpenSession), now);
            showQcFiles();
        }
        return;
    }
    if (keys & Keypad::F4) { // The list again.
        files.close();
        files.refresh();
        showQcFiles();
        return;
    }
    const int page = QcFileBrowser::Rows * (events.repeat & (Keypad::Left | Keypad::Right) ? 10 : 1);
    const int delta = keys & Keypad::F3 ? (files.atLastCheck() ? -INT32_MAX : INT32_MAX) :
                      keys & (Keypad::Left | Keypad::F1) ? -page : keys & (Keypad::Right | Keypad::F2) ? page :
                      keys & Keypad::Up ? -1 : keys & Keypad::Down ? 1 : 0;
    if (delta && files.moveCheck(delta)) {
        if (files.error()) view_.notify(Tooltip::Critical, files.error(), now);
        showQcFiles();
    }
}
void ApplicationController::deleteQcFile(uint32_t now) {
    confirmationHandler_ = nullptr;
    confirmationQcFiles_ = false;
    panel_ = Panel::QcFiles;
    if (qcFiles_ && (!fs_.mounted() || fs_.readOnly() || !qcFiles_->eraseSelected())) view_.notify(Tooltip::Critical, tr(TextId::LogDeleteFailed), now);
    showQcFiles();
}
void ApplicationController::clearQcFiles(uint32_t now) {
    confirmationHandler_ = nullptr;
    confirmationQcFiles_ = false;
    panel_ = Panel::QcFiles;
    if (qcFiles_) {
        const unsigned erased = fs_.mounted() && !fs_.readOnly() ? qcFiles_->eraseAll() : 0;
        if (qcFiles_->count() || qcFiles_->error()) view_.notify(Tooltip::Critical, tr(TextId::LogDeleteFailed), now);
        else if (erased) view_.notify(Tooltip::Done, tr(TextId::MsgQcFilesCleared), now);
    }
    showQcFiles();
}
// From Settings: the browser only for the count and the deletion, freed at once (the LVGL heap is
// Settings' own meanwhile); the confirmation goes back to Clear files.
namespace {
QcFileBrowser *qcBrowser(bool fahrenheit) {
    void *memory = lv_malloc(sizeof(QcFileBrowser));
    return memory ? new (memory) QcFileBrowser(fahrenheit) : nullptr;
}
void release(QcFileBrowser *browser) {
    if (!browser) return;
    browser->~QcFileBrowser();
    lv_free(browser);
}
} // namespace
void ApplicationController::confirmClearQcLogs(uint32_t now) {
    auto *files = qcBrowser(prefs_.meter.temperature.fahrenheit);
    if (!files) { view_.notify(Tooltip::Critical, tr(TextId::MsgNotEnoughMemoryForTheSessionList), now); return; }
    const bool listed = files->refresh();
    const unsigned count = files->count();
    const char *error = files->error();
    release(files);
    if (!listed) { view_.notify(Tooltip::Critical, error ? error : tr(TextId::MsgCannotReadTheLogsDirectory), now); return; }
    if (!count) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgNoQcLogs), now); return; }
    // The count of the newest QcFileBrowser::MaxFiles: all of them are deleted.
    i18n::format<TextId::LogDeleteNotice>(confirmationText_, sizeof confirmationText_, i18n::Integer(long(count)), "QC#####.CSV");
    confirmOperation(ui::Confirmation(tr(TextId::SettingsClearQcLogs), tr(TextId::LogDeleteAll), confirmationText_),
                     &ApplicationController::clearQcLogs);
}
void ApplicationController::clearQcLogs(uint32_t now) {
    auto *files = fs_.mounted() && !fs_.readOnly() ? qcBrowser(prefs_.meter.temperature.fahrenheit) : nullptr;
    bool failed = !files;
    unsigned erased = 0;
    if (files) {
        erased = files->eraseAll();
        failed = files->count() || files->error();
        release(files);
    }
    if (failed) view_.notify(Tooltip::Critical, tr(TextId::LogDeleteFailed), now);
    else if (erased) view_.notify(Tooltip::Done, tr(TextId::MsgQcFilesCleared), now);
    leaveConfirmation(now); // Clear files, on QC logs.
}
ui::SoftKeys ApplicationController::qcFilesSoftKeys() const {
    ui::SoftKeys keys;
    keys.keys[3] = {TextId::Back, "", true};
    if (!qcFiles_) return keys;
    if (!qcFiles_->viewing()) {
        if (qcFiles_->count()) {
            keys.keys[0] = {TextId::QcStatistics, "", true}; // MENU opens the log.
            keys.keys[1] = {TextId::MsgDelete, TextId::MsgAll, true};
            keys.keys[2] = {TextId::MsgDelete, "", true};
        }
        return keys;
    }
    keys.keys[0] = {TextId::KeyPreviousPage, "", qcFiles_->firstCheck() > 0};
    keys.keys[1] = {TextId::KeyNextPage, "", qcFiles_->firstCheck() + qcFiles_->pageChecks() < qcFiles_->checks()};
    keys.keys[2] = {TextId::MsgJump, qcFiles_->atLastCheck() ? "|<" : ">|", qcFiles_->checks() > 1};
    return keys;
}
} // namespace openosc
