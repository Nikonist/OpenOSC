#include "openosc/platform/watchdog.hpp"
#include "openosc/recovery/controller.hpp"
#include "openosc/platform/input.hpp"

namespace openosc {
void RecoveryController::checkFat() {
    Watchdog::expect(LongOperationMs);
    if (!storageReady_) { message("FAT CHECK FAILED", disk_.error() ? disk_.error() : "NOR NOT AVAILABLE"); return; }
    if (!fs_.unmount()) { message("FAT CHECK FAILED", "CANNOT FINISH FATFS WRITES"); return; }
    if (!fatCheck_.inspect()) { message("FAT CHECK FAILED", fatCheck_.error()); return; }
    state_ = State::FatReport;
    views_.fatReport(fatCheck_.report());
}
void RecoveryController::repairFat() {
    const auto remedy = fatCheck_.report().remedy();
    if (remedy == fat::Remedy::Computer) {
        disk_.allowHostRepair(); // Until the host releases the disk (releaseHost).
        showMain();
        return;
    }
    const bool restore = remedy == fat::Remedy::RestoreMirror;
    const bool done = restore ? fatCheck_.restoreMirror() : fatCheck_.repair();
    if (!done) { message(restore ? "FAT COPY RESTORE FAILED" : "FAT REPAIR FAILED", fatCheck_.error()); return; }
    state_ = State::FatReport;
    views_.fatReport(fatCheck_.report());
}
void RecoveryController::fatReportKey(uint32_t key) {
    if (!(key & (Keypad::F4 | Keypad::Menu))) return;
    if ((key & Keypad::F4) || fatCheck_.report().remedy() == fat::Remedy::None) {
        fatCheck_.finishInspection();
        if (updateFolderError_) prepareUpdateFolder();
        showMain();
        return;
    }
    state_ = State::Confirm;
    yes_ = false;
    drawConfirm();
}
}
