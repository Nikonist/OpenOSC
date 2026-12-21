#include "openosc/application/controller.hpp"
#include "openosc/i18n/text.hpp"
#include <cstdio>
#include <cstring>

namespace openosc {
void ApplicationController::startScreenshot(uint32_t now) {
    if (screenLease_.busy(now)) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgScreenshotUsbScreenTransferInProgress),now); return; }
    if (data_.scopeArena().busy()&scope::AcquisitionArena::Trial) {
        view_.notify(Tooltip::Unavailable, tr(TextId::MsgScreenshotAcquisitionBusy),now);
        return;
    }
#ifdef OPENOSC_GD32H737
    if (!data_.pauseForScreenshot(true)) {
        view_.notify(Tooltip::Unavailable, tr(TextId::MsgScreenshotAcquisitionBusy), now);
        return;
    }
#endif
    screenLease_.revoke(); // An idle stream's buffer is taken: its late reads are refused.
    view_.dismissNotice(ApplicationView::Notice::ScreenshotSaved);
    lv_refr_now(nullptr);
    display_.settle(); // The frame just drawn is on screen: front() is it.
    auto *snapshot=screenshot::snapshotFrame(display_.frame());
    if (!shots_.start(snapshot,data_.scopeArena())) {
#ifdef OPENOSC_GD32H737
        data_.pauseForScreenshot(false);
#endif
        if (imageShowing_) loadImage(now);
        view_.notify(Tooltip::Critical, shots_.error(),now); return;
    }
    if (imageShowing_) showImages();
    shotProgress_=0;
    screenshotProgress(now);
}
// "Saving screenshot: N%" for shotProgress_. Its own frame (as finishScreenshot's): the text is not
// on the stack of the caller's refresh and file work.
[[gnu::noinline]] void ApplicationController::screenshotProgress(uint32_t now) {
    char progress[64];
    i18n::format<TextId::ScreenshotSaving>(progress, sizeof progress, i18n::Integer(long(shotProgress_)));
    view_.notify(Tooltip::Progress, progress, now);
}
[[gnu::noinline]] void ApplicationController::finishScreenshot(uint32_t now) {
    if (imageShowing_) loadImage(now);
#ifdef OPENOSC_GD32H737
    data_.pauseForScreenshot(false);
#endif
    if (!shots_.succeeded()) {
        view_.notify(Tooltip::Critical, shots_.error(), now);
        return;
    }
    const char *path = shots_.path();
    const char *separator = std::strrchr(path, '/');
    char message[96];
    i18n::format<TextId::ScreenshotSaved>(message, sizeof message, separator ? separator + 1 : path);
    view_.notify(Tooltip::Done, message, now, ApplicationView::Notice::ScreenshotSaved);
}
}
