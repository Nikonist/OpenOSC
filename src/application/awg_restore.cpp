#include "openosc/application/controller.hpp"
#include "openosc/settings/json_workspace.hpp"
#include <memory>
#include <new>
#include <type_traits>

namespace openosc {
// Before USB, key handling or any other owner can start the generator. Reuse the idle settings
// workspace for the bounded CSV read, even on a headless boot before LVGL is initialized.
bool ApplicationController::restoreAwgFile() {
    static_assert(sizeof(AwgFiles) + alignof(AwgFiles) - 1 <= JsonWorkspace::TextCapacity);
    JsonWorkspace::Text work;
    if (!work) return false;
    void *space = work.data();
    size_t room = work.capacity();
    auto &files = *new (std::align(alignof(AwgFiles), sizeof(AwgFiles), space, room)) AwgFiles(fs_);
    auto &output = data_.generator();
    bool loaded = false;
    if (files.open(preferences_.awgFile()) && output.beginArbitrary(&files) == generator::ArbitraryBanks::Stage::Ready) {
        generator::OutputStage<std::remove_reference_t<decltype(output)>> stage(output, &files);
        AwgFiles::Step step;
        do { step = files.read(stage); } while (step == AwgFiles::Step::More);
        loaded = step == AwgFiles::Step::Done && commitArbitrary(&files, files.points(), generator::ArbitrarySource::File, 0);
        if (!loaded) output.abortArbitrary(&files);
    }
    files.~AwgFiles();
    return loaded;
}

bool ApplicationController::restoreStartupOutput(const PreferencesResult &applied) {
    // Restore the table even with a built-in shape selected. Only Arbitrary needs it to start.
    const bool loaded = *preferences_.awgFile() && restoreAwgFile();
    if (!GeneratorStartup::restores(prefs_, applied.generator)) return false;
    if (data_.generator().settings().arbitrary() && !loaded) return false;
    return requestGeneratorOutput(true, 0);
}
} // namespace openosc
