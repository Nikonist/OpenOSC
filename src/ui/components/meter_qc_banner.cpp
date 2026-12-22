#include "openosc/ui/components/meter_qc_banner.hpp"
#include "openosc/i18n/text.hpp"
#include <cstring>

namespace openosc::ui {
void MeterQcBanner::build() {
    box_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(box_);
    lv_obj_set_pos(box_, 0, top_);
    lv_obj_set_size(box_, Width, Height);
    lv_obj_set_scrollable(box_, false);
    lv_obj_set_style_radius(box_, 6, 0);
    lv_obj_set_style_bg_opa(box_, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(box_, lv_color_hex(NoneBand), 0);
    verdict_ = Elements::label(box_, "--", 8, 6);
    lv_obj_set_style_text_font(verdict_, Elements::font(24), 0);
    lv_obj_set_size(verdict_, 150, 34);
    limits_ = Elements::label(box_, "", 160, 5);
    counts_ = Elements::label(box_, "", 160, 22);
    for (auto *label : {limits_, counts_}) {
        lv_obj_set_style_text_font(label, Elements::font(12), 0);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_size(label, Width - 168, 14);
    }
}
void MeterQcBanner::show(const View &view) {
    active_ = view.active;
    if (!view.active) {
        if (box_) lv_obj_delete(box_);
        box_ = verdict_ = limits_ = counts_ = nullptr;
        return;
    }
    if (!parent_) return;
    if (!box_) build();
    const auto verdict = view.verdict;
    lv_obj_set_style_bg_color(box_, lv_color_hex(verdict == dmm::QcVerdict::Pass ? PassBand : verdict == dmm::QcVerdict::Fail ? FailBand : NoneBand), 0);
    const char *word = view.label ? view.label : verdict == dmm::QcVerdict::Pass ? tr(TextId::QcPass) : verdict == dmm::QcVerdict::Fail ? tr(TextId::QcFail) : "--";
    if (std::strcmp(lv_label_get_text(verdict_), word)) {
        // The 32-pixel numeric face lacks the glyphs used by localized verdicts.
        const unsigned size = Elements::textWidth(word, 24) <= 150 ? 24 : 14;
        lv_obj_set_y(verdict_, size == 24 ? 6 : 11);
        lv_obj_set_style_text_font(verdict_, Elements::font(size), 0);
        lv_label_set_text(verdict_, word);
    }
    Elements::textColor(verdict_, color(verdict));
    if (std::strcmp(lv_label_get_text(limits_), view.limits)) lv_label_set_text(limits_, view.limits);
    if (std::strcmp(lv_label_get_text(counts_), view.counts)) lv_label_set_text(counts_, view.counts);
    Elements::textColor(limits_, Muted);
    Elements::textColor(counts_, Muted);
}
} // namespace openosc::ui
