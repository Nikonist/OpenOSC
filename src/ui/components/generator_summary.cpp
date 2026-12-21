#include "openosc/ui/components/generator_summary.hpp"
#include "openosc/ui/text_direction.hpp"
#include <cstdio>
#include <cstring>
#include <new>

namespace openosc::ui {
namespace { constexpr int Width = 296; }
struct GeneratorSummary::Content {
    struct Field {
        TextId caption = TextId::Count, valueId = TextId::Count;
        char value[32]{};
        struct Line { const char *text; const lv_font_t *font; } lines[2]{};
    } fields[4];
    unsigned count;
    uint32_t language;
    uint32_t panel, muted, foreground;
};
void GeneratorSummary::create(lv_obj_t *parent, const Theme &theme) {
    root_ = lv_obj_create(parent);
    lv_obj_remove_style_all(root_);
    lv_obj_set_scrollable(root_, false);
    lv_obj_set_size(root_, Width, 30);
    hide();
    auto *storage = lv_malloc(sizeof(Content));
    content_ = storage ? new (storage) Content{} : nullptr;
    if (!content_) return;
    content_->panel = theme.panel;
    content_->muted = theme.muted;
    content_->foreground = theme.foreground;
    lv_obj_add_event_cb(root_, [](lv_event_t *event) { lv_free(lv_event_get_user_data(event)); }, LV_EVENT_DELETE, content_);
    lv_obj_add_event_cb(root_, draw, LV_EVENT_DRAW_MAIN, content_);
}
void GeneratorSummary::place(int y) {
    lv_obj_set_pos(root_, 12, y);
    lv_obj_set_hidden(root_, false);
}
void GeneratorSummary::fields(unsigned count) {
    if (!content_ || count > 4) return;
    if (content_->count == count && content_->language == i18n::revision()) return;
    content_->language = i18n::revision();
    content_->count = count;
    for (auto &field : content_->fields) field = {};
    lv_obj_invalidate(root_);
}
void GeneratorSummary::item(unsigned index, TextId caption, TextRef value) {
    if (!content_ || index >= content_->count) return;
    auto &field = content_->fields[index];
    if (field.caption == caption && field.valueId == value.id && (value.localized() || !std::strcmp(field.value, value.raw))) return;
    field.caption = caption;
    field.valueId = value.id;
    if (!value.localized()) {
        std::snprintf(field.value, sizeof field.value, "%s", value.raw);
        value = field.value;
    }
    const int width = (Width + 4) / int(content_->count) - 10;
    const auto policy = TextPolicy::faces(Elements::font(12), Elements::font(11));
    const auto fit = [&](TextRef ref) {
        const auto candidates = TextCandidates::of(ref);
        const auto choice = TextFit::choose(candidates, policy, width, 16);
        TextDiagnostics::report("GeneratorSummary", candidates, policy, choice, width, 16);
        return Content::Field::Line{choice.text, choice.font};
    };
    field.lines[0] = fit(caption);
    field.lines[1] = fit(value);
    lv_obj_invalidate(root_);
}
void GeneratorSummary::draw(lv_event_t *event) {
    const auto &data = *static_cast<Content *>(lv_event_get_user_data(event));
    if (!data.count) return;
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(static_cast<lv_obj_t *>(lv_event_get_target(event)), &area);
    const int pitch = (lv_area_get_width(&area) + 4) / int(data.count);
    lv_draw_rect_dsc_t box;
    lv_draw_rect_dsc_init(&box);
    box.bg_color = lv_color_hex(data.panel);
    box.bg_opa = LV_OPA_COVER;
    box.radius = 3;
    lv_draw_label_dsc_t label;
    TextDirection::init(label);
    label.text_local = 1;
    for (unsigned i = 0; i < data.count; ++i) {
        const auto &field = data.fields[i];
        const int x = area.x1 + int(i) * pitch;
        const lv_area_t card{x, area.y1, x + pitch - 5, area.y2};
        lv_draw_rect(layer, &box, &card);
        for (int line = 0; line < 2; ++line) {
            label.font = field.lines[line].font;
            label.text = field.lines[line].text;
            label.color = lv_color_hex(line ? data.foreground : data.muted);
            const int y = area.y1 + line * 14;
            const lv_area_t bounds{x + 3, y, card.x2 - 3, y + 15};
            lv_draw_label(layer, &label, &bounds);
        }
    }
}
} // namespace openosc::ui
