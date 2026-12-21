#include "openosc/application/boot_guard.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/settings/run_mode.hpp"
#include "openosc/storage/directories.hpp"
#include "openosc/storage/filesystem.hpp"
#include "openosc/storage/json_files.hpp"
#include "openosc/storage/layout.hpp"
#include <cstring>

namespace openosc {
namespace {
// The only contents the guard writes; anything else is not a valid guard file (Pending).
static_assert(GuardedRunMode < 10);
template <size_t N> struct GuardRecord {
    char text[N]{};
    constexpr GuardRecord(const char (&json)[N]) {
        for (size_t i = 0; i < N; ++i) text[i] = json[i] == '#' ? char('0' + GuardedRunMode) : json[i];
    }
};
constexpr GuardRecord Starting{R"({"profile":#,"state":"starting"})"};
constexpr GuardRecord Confirmed{R"({"profile":#,"state":"ok"})"};
constexpr GuardRecord Stopped{R"({"profile":#,"state":"stopped"})"};
bool equal(const char *json, size_t bytes, const char *text) { return bytes == std::strlen(text) && !std::memcmp(json, text, bytes); }
} // namespace

// Read only (JsonFiles::read): unlike the theme and calibration profiles, nothing is archived.
BootGuard::State BootGuard::read() {
    if (!fs_.mounted()) return State::Unreadable;
    char json[64];
    size_t bytes = 0;
    switch (JsonFiles::read(storage::Layout::BootGuardFile, json, sizeof json, bytes)) {
    case JsonFiles::ReadResult::StorageError: return State::Unreadable;
    case JsonFiles::ReadResult::BadSize: return State::Pending;
    case JsonFiles::ReadResult::Complete:
        return equal(json, bytes, Confirmed.text) || equal(json, bytes, Stopped.text) ? State::Clear : State::Pending;
    case JsonFiles::ReadResult::Missing: break;
    }
    // No current file: only a previous one means a write was cut between its renames.
    switch (JsonFiles::read(storage::Layout::BootGuardPrevious, json, sizeof json, bytes)) {
    case JsonFiles::ReadResult::Missing: return State::Clear;
    case JsonFiles::ReadResult::StorageError: return State::Unreadable;
    default: return State::Pending;
    }
}
bool BootGuard::write(const char *text) {
    return fs_.mounted() && storage::ensureDirectory(storage::Layout::Settings) == FR_OK &&
           JsonFiles::write(storage::Layout::BootGuardFile, text, std::strlen(text));
}
bool BootGuard::arm() { return write(Starting.text); }
bool BootGuard::confirm() { return write(Confirmed.text); }
bool BootGuard::stop() { return write(Stopped.text); }

BootGuard::Start BootGuard::start(uint32_t requested, Setting &setting) {
    constexpr TextId Unavailable = TextId::BootGuardUnavailable, None = TextId::Count;
    if (requested != GuardedRunMode) return {requested, false, None};
    switch (read()) {
    case State::Clear: return arm() ? Start{requested, true, None} : Start{0, false, Unavailable};
    case State::Unreadable: return {0, false, Unavailable}; // Not evidence of a failed start: nothing written.
    case State::Pending: break;
    }
    // An unconfirmed start forces the default profile.
    if (!setting.saveRunMode(0)) return {0, false, TextId::BootGuardNotConfirmed};
    stop(); // Safe only now: the default is already saved. A failed write leaves a harmless marker.
    return {0, false, TextId::BootGuardNotConfirmedSaved};
}
} // namespace openosc
