// Keep each DMM function's limits separate. Only parameters survive a restart.
#include "openosc/application/controller.hpp"
#include "openosc/measurement/meter_function.hpp"
#include "openosc/measurement/dmm/qc_statistics.hpp"
#include "openosc/settings/json_workspace.hpp"
#include "openosc/storage/directories.hpp"
#include "openosc/storage/json_files.hpp"
#include "openosc/storage/layout.hpp"
#include <new>

namespace openosc {
namespace {
constexpr const char *SettingsPath = "/openosc/SETTINGS/qc.json";
constexpr size_t Capacity = JSON_OBJECT_SIZE(MeterFunctionCount) + MeterFunctionCount * JSON_OBJECT_SIZE(10) + 512;
static_assert(MeterFunctionCount == unsigned(dmm::Function::Unknown));

dmm::QcSettings decode(JsonObjectConst profile, dmm::Function function) {
    dmm::QcSettings s;
    if (!dmm::QcSettings::supported(function) || !profile) return s;
    s.function = function;
    s.beep = profile["beep"] | true;
    s.directional = profile["directional"] | false;
    s.mode = profile["mode"] == 1 ? dmm::QcMode::Limits : dmm::QcMode::Tolerance;
    s.tolerancePermille = profile["tolerance"] | uint16_t(50);
    s.cpkOnScreen = profile["cpk_on_screen"] | false;
    const unsigned parts = profile["statistics_parts"] | 0U; // 0: all parts, else the last N.
    for (unsigned i = 0; i < dmm::QcStatistics::WindowCount; ++i) if (dmm::QcStatistics::Windows[i] == parts) s.statisticsWindow = uint8_t(i);
    const auto read = [&](const char *key, const char *flag, double &value) {
        if (!profile[key].is<double>() || !(profile[flag] | true)) return false;
        value = profile[key].as<double>();
        return true;
    };
    s.nominalSet = read("nominal", "nominal_set", s.nominal);
    s.lowSet = read("low", "low_set", s.low);
    s.highSet = read("high", "high_set", s.high);
    return s.valid() ? s : dmm::QcSettings{};
}
} // namespace

bool ApplicationController::ensureQcProfiles() {
    if (qcProfiles_) return true;
    void *memory = lv_malloc(sizeof(QcProfiles));
    if (!memory) return false;
    qcProfiles_ = new (memory) QcProfiles;
    return true;
}
void ApplicationController::selectQcProfile(dmm::Function f) {
    if (!dmm::QcSettings::supported(f)) { qc_ = {}; return; }
    if (!qcLoaded_ && fs_.mounted()) qcLoaded_ = loadQc();
    qc_ = qcProfiles_ ? qcProfiles_->byFunction[unsigned(f)] : dmm::QcSettings{};
    qc_.function = f;
}
bool ApplicationController::loadQc() {
    if (!JsonWorkspace::idle()) return false;
    JsonWorkspace::Text text;
    JsonWorkspace::Document<Capacity> document;
    if (!text || !document) return false;
    size_t bytes = 0;
    const auto result = JsonFiles::read(SettingsPath, text.data(), text.capacity(), bytes);
    if (result == JsonFiles::ReadResult::StorageError) return false;
    if (result != JsonFiles::ReadResult::Complete || deserializeJson(*document, static_cast<const char *>(text.data()), bytes)) return true;
    if (!ensureQcProfiles()) return false;
    const auto root = document->as<JsonObjectConst>();
    const unsigned legacy = root["function"] | MeterFunctionCount; // Original single-function file.
    for (unsigned i = 0; i < MeterFunctionCount; ++i) {
        if (qcProfiles_->byFunction[i].function != dmm::Function::Unknown) continue; // Edited before mounting.
        const auto profile = i == legacy ? root : root[MeterFunctions[i].key].as<JsonObjectConst>();
        qcProfiles_->byFunction[i] = decode(profile, dmm::Function(i));
    }
    return true;
}
bool ApplicationController::storeQc() {
    if (!fs_.mounted() || fs_.readOnly() || !JsonWorkspace::idle() ||
        storage::ensureDirectory(storage::Layout::Settings) != FR_OK) return false;
    JsonWorkspace::Text text;
    JsonWorkspace::Document<Capacity> document;
    if (!text || !document) return false;
    for (const auto &s : qcProfiles_->byFunction) {
        if (!dmm::QcSettings::supported(s.function)) continue;
        auto profile = document->createNestedObject(MeterFunctions[unsigned(s.function)].key);
        profile["mode"] = unsigned(s.mode);
        profile["beep"] = s.beep;
        profile["directional"] = s.directional;
        profile["tolerance"] = s.tolerancePermille;
        if (s.cpkOnScreen) profile["cpk_on_screen"] = true;
        if (s.statisticsWindow) profile["statistics_parts"] = dmm::QcStatistics::window(s.statisticsWindow);
        if (s.nominalSet) profile["nominal"] = s.nominal;
        if (s.lowSet) profile["low"] = s.low;
        if (s.highSet) profile["high"] = s.high;
    }
    if (document->overflowed()) return false;
    const size_t bytes = serializeJson(*document, text.data(), text.capacity());
    return bytes && bytes < text.capacity() && JsonFiles::write(SettingsPath, text.data(), bytes);
}
} // namespace openosc
