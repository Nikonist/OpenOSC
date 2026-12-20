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
    verdict_ = Elements::label(box_, "--", 8, 3);
    lv_obj_set_style_text_font(verdict_, Elements::font(32), 0);
    lv_obj_set_size(verdict_, 150, 34);
    limits_ = Elements::label(box_, "", 160, 5);
    counts_ = Elements::label(box_, "", 160, 22);
    for (auto *label : {limits_, counts_}) {
        lv_obj_set_style_text_font(label, Elements::font(12), 0);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_size(label, Width - 168, 14);
    }
    lv_obj_set_hidden(box_, true);
}
void MeterQcBanner::show(const View &view) {
    active_ = view.active;
    if (!box_) {
        if (!view.active || !parent_) return;
        build();
    }
    lv_obj_set_hidden(box_, !view.active);
    if (!view.active) return;
    const auto verdict = view.verdict;
    lv_obj_set_style_bg_color(box_, lv_color_hex(verdict == dmm::QcVerdict::Pass ? PassBand : verdict == dmm::QcVerdict::Fail ? FailBand : NoneBand), 0);
    const char *word = verdict == dmm::QcVerdict::Pass ? tr(TextId::QcPass) : verdict == dmm::QcVerdict::Fail ? tr(TextId::QcFail) : "--";
    if (std::strcmp(lv_label_get_text(verdict_), word)) lv_label_set_text(verdict_, word);
    Elements::textColor(verdict_, color(verdict));
    if (std::strcmp(lv_label_get_text(limits_), view.limits)) lv_label_set_text(limits_, view.limits);
    if (std::strcmp(lv_label_get_text(counts_), view.counts)) lv_label_set_text(counts_, view.counts);
    Elements::textColor(limits_, Muted);
    Elements::textColor(counts_, Muted);
}
} // namespace openosc::ui
