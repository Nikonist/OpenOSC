#pragma once
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/text_fit.hpp"

namespace openosc::ui {
// Four compact readouts in one LVGL object, leaving room for the editor and the CSV preview.
class GeneratorSummary {
public:
    void create(lv_obj_t *parent, const Theme &theme);
    void place(int y);
    void hide() { lv_obj_set_hidden(root_, true); }
    void fields(unsigned count);
    void item(unsigned index, TextId caption, TextRef value);
private:
    struct Content;
    static void draw(lv_event_t *event);
    lv_obj_t *root_ = nullptr;
    Content *content_ = nullptr;
};
} // namespace openosc::ui
