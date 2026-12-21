#include "openosc/ui/scope/model.hpp"
#include "openosc/ui/scope/column_cache.hpp"

#ifdef OPENOSC_GD32H737
#define SCOPE_PLOT_SECTION ".gd32_cpu_axi.plot"
#else
#define SCOPE_PLOT_SECTION ".scope_plot"
#endif

namespace openosc::plot {
Storage &applicationStorage() {
    // Scope drawing callbacks and readouts use this storage on the CPU.
    alignas(32) static Storage storage __attribute__((section(SCOPE_PLOT_SECTION)));
    static_assert(sizeof(Storage) < 128 * 1024, "Scope plot exceeds its AXI memory budget");
    return storage;
}
ColumnCache &applicationColumns() {
    static ColumnCache columns; // DTCM: the reduction writes it column by column.
    return columns;
}
scope::SpectrumStorage &applicationSpectrum() {
    // Zero-wait DTCM: the transform would otherwise spend tens of milliseconds in
    // non-cached AXI SRAM, stalling the main loop and the masters that share that bus.
    static scope::SpectrumStorage spectrum;
    return spectrum;
}
} // namespace openosc::plot
