#pragma once
#include "openosc/data/trend_graph.hpp"
#include "openosc/power/battery.hpp"
#include "openosc/settings/theme.hpp"
#include "lvgl.h"

namespace openosc::ui {
// Only references to the recorder's current window. A scan may replace it between frames.
struct RecorderFrame {
    enum class Phase : uint8_t { Ready, Recording, Saving, Loading, Held, SourceHeld, Failed };
    enum class Browser : uint8_t { Closed, List, Delete, DeleteAll, Clearing };
    Phase phase = Phase::Ready;
    static constexpr unsigned Page = 5;
    const char *files[Page]{};
    unsigned selected = 0;
    Browser browser = Browser::Closed;
    bool browsing() const { return browser != Browser::Closed; }
    const TrendGraph *graph = nullptr;
    const char *input = "CH1", *field = "Vpp", *unit = "V", *file = "", *message = nullptr;
    double low = 0, high = 0;
    dmm::LogStatus status = dmm::LogStatus::NoData;
    uint64_t elapsed = 0, cursorTime = 0;
    unsigned cursor = 0, zoom = 1, progress = 0;
    uint32_t count = 0;
    bool meter = false, returnToMeter = false, warning = false;
    // Ready or Recording with the graph frozen by HOLD (GitHub #681): its cursor reads the columns while
    // the count and the elapsed time go on.
    bool frozen = false;
    uint8_t warningColor = 0;
    power::BatteryState battery; // The header's icon and percentage: recording blocks the automatic power-off.
};
class RecorderView {
public:
    void create(const Theme &theme);
    void show(const RecorderFrame &frame);
    void destroy();
private:
    static void draw(lv_event_t *event);
    void header(lv_layer_t *layer) const;
    void battery(lv_layer_t *layer) const;
    void graph(lv_layer_t *layer) const;
    void footer(lv_layer_t *layer) const;
    lv_obj_t *root_ = nullptr;
    const Theme *theme_ = nullptr;
    RecorderFrame frame_;
};
} // namespace openosc::ui
