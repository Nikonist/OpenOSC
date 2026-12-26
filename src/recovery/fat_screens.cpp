#include "openosc/recovery/screens.hpp"

namespace openosc {
void RecoveryScreens::fatReport(const fat::Report& r) {
    struct Line { const char* footer; const char* state; uint16_t color; };
    static constexpr Line Lines[] = { // By fat::Remedy.
        {"MENU=RETURN  F4=BACK", "CLEAN", Display::Green},
        {"MENU=REPAIR OPTIONS  F4=BACK", "REPAIR AVAILABLE", Display::Cyan},
        {"MENU=RESTORE OPTIONS  F4=BACK", "FAT COPY RESTORE AVAILABLE", Display::Cyan},
        {"MENU=PC REPAIR OPTIONS  F4=BACK", "REPAIR ON PC REQUIRED", Display::Red},
    };
    const auto& line = Lines[unsigned(r.remedy())];
    frame("FAT CHECK REPORT", line.footer);
    screen_.text(8, 36, "FAT:"); screen_.number(38, 36, r.bits);
    screen_.text(84, 36, line.state, line.color);
    const char* labels[] = {"FILES / DIRECTORIES:", "ERASED DIRECTORY ENTRIES:", "UNLINKED CLUSTERS:",
                           "CHAIN / ENTRY ERRORS:", "FAT COPY MISMATCHES:", "METADATA FIXES:", "FREE CLUSTERS:"};
    const uint32_t values[] = {r.files, r.erasedEntries, r.lostClusters, r.chainErrors + r.invalidEntries,
                              r.mirrorErrors, r.directorySizes + r.longChains + r.dirty + r.label + r.info, r.freeClusters};
    for (unsigned i = 0; i < sizeof values / sizeof *values; ++i) {
        screen_.text(8, 58 + i * 18, labels[i]); screen_.number(182, 58 + i * 18, values[i]);
    }
    screen_.text(222, 58, "/"); screen_.number(236, 58, r.directories);
    screen_.text(8, 196, "CHECK DOES NOT WRITE TO THE DISK.");
    screen_.present();
}
void RecoveryScreens::fatConfirm(const fat::Report& r, bool yes) {
    if (r.remedy() == fat::Remedy::Computer) fatComputerConfirm(yes);
    else if (r.remedy() == fat::Remedy::RestoreMirror) fatMirrorConfirm(r, yes);
    else fatRepairConfirm(r, yes);
}
void RecoveryScreens::fatComputerConfirm(bool yes) {
    confirm("ALLOW REPAIR ON PC?", "THE PC CAN WRITE TO THE DAMAGED USB DISK.", yes);
    screen_.text(8, 64, "COPY YOUR FILES TO THE PC FIRST.", Display::Red);
    screen_.text(8, 84, "WINDOWS: CHKDSK X: /F   LINUX: FSCK.FAT");
    screen_.text(8, 104, "OPENOSC CHECKS THE DISK AGAIN AFTERWARDS.");
    screen_.present();
}
void RecoveryScreens::fatRepairConfirm(const fat::Report& r, bool yes) {
    confirm("REPAIR FAT?", "FILESYSTEM METADATA WILL BE CHANGED.", yes);
    screen_.text(8, 64, "UNLINKED CLUSTERS:"); screen_.number(122, 64, r.lostClusters);
    screen_.text(8, 84, "UNLINKED DATA WILL BE FREED.", Display::Red);
    screen_.text(8, 104, "KEEP POWER ON UNTIL COMPLETE.");
    if (r.longChains) { screen_.text(8, 118, "FILES CUT TO RECORDED SIZE:"); screen_.number(182, 118, r.longChains); }
    screen_.present();
}
void RecoveryScreens::fatMirrorConfirm(const fat::Report& r, bool yes) {
    confirm("RESTORE FAT COPY?", "DAMAGED FAT SECTORS WILL BE REWRITTEN.", yes);
    screen_.text(8, 64, "SECTORS WITH ERASED PAGES:"); screen_.number(176, 64, r.erasedFatSectors);
    screen_.text(8, 84, "EACH IS COPIED FROM THE INTACT FAT COPY.");
    screen_.text(8, 104, "KEEP POWER ON UNTIL COMPLETE.", Display::Red);
    screen_.present();
}
void RecoveryScreens::fatFormatConfirm(bool yes) {
    confirm("FORMAT EXTERNAL DISK?","ALL FILES AND USER ZERO WILL BE LOST",yes);
    screen_.text(8,64,"FACTORY / RECOVERY / APPLICATION ARE KEPT.");
    screen_.text(8,84,"KEEP POWER ON UNTIL COMPLETE.",Display::Red);
    screen_.present();
}
}
