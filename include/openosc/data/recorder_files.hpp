#pragma once
#include "openosc/data/file_catalog.hpp"
#include "openosc/data/trend_recorder.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/storage/layout.hpp"
#include "openosc/storage/open_readers.hpp"
#include <cstring>

namespace openosc {
// LOGS is shared with the DMM. List and delete only Recorder files, including
// recoverable rows left in a temporary file after an interrupted recording.
inline FileCatalog::Profile recorderFileProfile() {
    const auto accepts = [](const char *name) {
        if (std::strlen(name) != 12 || std::strncmp(name, TrendRecorder::Prefix, 3)) return false;
        for (unsigned i = 3; i < 8; ++i) if (name[i] < '0' || name[i] > '9') return false;
        return !std::strcmp(name + 8, ".CSV") || !std::strcmp(name + 8, ".TMP");
    };
    const auto read = tr(TextId::MsgLogsDirectoryReadFailed);
    const auto erase = tr(TextId::LogDeleteFailed);
    const auto busy = tr(TextId::MsgFinishActiveOperationsFirst);
    return {storage::Layout::Logs, accepts, &storage::openReaders, {read, read, erase, busy, busy, busy, erase, read}};
}
} // namespace openosc
