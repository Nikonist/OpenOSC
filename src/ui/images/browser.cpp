#include "openosc/ui/images/browser.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/storage/layout.hpp"
#include "openosc/ui/components/menu_row.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include <algorithm>
#include <cstdio>

namespace openosc::ui {
namespace {
lv_obj_t *text(lv_obj_t *parent,const char *value,int x,int y,int width) {
    auto *label=Elements::label(parent,value,x,y);
    lv_obj_set_size(label,width,18);
    lv_label_set_long_mode(label,LV_LABEL_LONG_MODE_DOTS);
    return label;
}
}
void ImageBrowserView::list(lv_obj_t *parent,const MenuPalette &palette,const ImageList &images) {
    char count[24];
    std::snprintf(count,sizeof count,"%u/%u",images.total ? images.selected+1 : 0,images.total);
    auto *counter=text(parent,count,230,7,62);
    lv_obj_set_style_text_align(counter,LV_TEXT_ALIGN_RIGHT,0);
    if (!images.total) {
        text(parent,images.empty ? images.empty : tr(TextId::NoScreenshots),12,66,280);
        text(parent,images.location ? images.location : storage::Layout::Screenshots,12,92,280);
        return;
    }
    // Five within the menu (ScreenLayout::MenuHeight); beside the waveform's frame when it shows.
    const int width=images.waveform.shown ? WaveformX-MenuRow::Gap-MenuRow::X : 290;
    for (unsigned i=0;i<images.visible && i<ImageList::Rows;++i)
        MenuRow().update(parent,32+i*26,24,images.names[i],images.values[i] ? images.values[i] : "",images.first+i==images.selected,palette,MenuRow::X,width);
    if (!images.waveform.shown) return;
    waveform(parent,palette,images.waveform);
    if (images.location) { // The folder shown, under the rows.
        auto *where=text(parent,images.location,MenuRow::X+MenuRow::Padding,LocationY,280);
        lv_obj_set_style_text_font(where,Elements::font(12),0);
        lv_obj_set_style_text_color(where,lv_color_hex(palette.secondary),0);
    }
}
// The frame over the rows' height: the selected row's whole name (up to TitleLines), the curve as
// GEN > Wave draws a loaded one, its points under it; the reason under the name when the file cannot load.
void ImageBrowserView::waveform(lv_obj_t *parent,const MenuPalette &palette,const ImageList::Waveform &waveform) {
    auto *frame=lv_obj_create(parent);
    lv_obj_remove_style_all(frame);
    lv_obj_set_pos(frame,WaveformX,WaveformY);
    lv_obj_set_size(frame,WaveformWidth,WaveformHeight);
    lv_obj_set_style_border_width(frame,1,0);
    lv_obj_set_style_border_color(frame,lv_color_hex(palette.secondary),0);
    lv_obj_set_style_border_opa(frame,LV_OPA_COVER,0);
    constexpr int inset=4,inner=WaveformWidth-2*inset,bottom=WaveformY+WaveformHeight-inset;
    const lv_font_t *font=Elements::font(12);
    const int line=lv_font_get_line_height(font);
    // Wrapped in the frame's width, an ellipsis at the foot of `height`.
    const auto paragraph=[&](const char *value,int y,int height,uint32_t color) {
        auto *label=Elements::label(parent,value,WaveformX+inset,y);
        lv_obj_set_style_text_font(label,font,0);
        lv_obj_set_style_text_color(label,lv_color_hex(color),0);
        lv_obj_set_size(label,inner,height);
        lv_label_set_long_mode(label,LV_LABEL_LONG_MODE_DOTS);
    };
    int y=WaveformY+inset;
    if (waveform.title) {
        const int height=std::min<int>(TextFit::measure(waveform.title,font,inner).y,TitleLines*line);
        paragraph(waveform.title,y,height,palette.text);
        y+=height+inset;
    }
    if (waveform.codes) {
        const int room=bottom-y-(waveform.note ? line+inset : 0);
        const int height=std::min(CurveHeight,room);
        if (height>=MinimumCurve) {
            generator::Settings settings;
            settings.shape=generator::Shape::Arbitrary;
            auto *curve=waveform_.create(parent);
            lv_obj_set_pos(curve,WaveformX+inset,y);
            lv_obj_set_size(curve,inner,height); // Under 50 px: the curve alone, no caption or footer.
            waveform_.update(settings,palette.accent,waveform.codes,waveform.points);
            y+=height+inset;
        }
    }
    if (waveform.note && bottom-y>=line) paragraph(waveform.note,y,bottom-y,waveform.codes ? palette.secondary : palette.text);
}
void ImageBrowserView::preview(lv_obj_t *parent,const MenuPalette &palette,const char *name,const uint16_t *pixels, bool fullSize, const char *keys) {
    lv_obj_clean(parent);
    if (!fullSize) { // The name, then what the keys do (the cards are hidden under the picture).
        const int hint = keys && *keys ? Elements::textWidth(keys) + 4 : 0;
        auto *title=text(parent,name,8,3,304-8-hint-6);
        lv_obj_set_style_text_color(title,lv_color_hex(palette.accent),0);
        if (hint) {
            auto *line=text(parent,keys,312-hint-4,3,hint);
            lv_obj_set_style_text_color(line,lv_color_hex(palette.secondary),0);
            lv_obj_set_style_text_align(line,LV_TEXT_ALIGN_RIGHT,0);
        }
    }
    bitmap_={};
    bitmap_.header.magic=LV_IMAGE_HEADER_MAGIC;
    bitmap_.header.cf=LV_COLOR_FORMAT_RGB565;
    bitmap_.header.w=fullSize ? 320 : screenshot::BitmapLayout::PreviewWidth;
    bitmap_.header.h=fullSize ? 240 : screenshot::BitmapLayout::PreviewHeight;
    bitmap_.header.stride=bitmap_.header.w*2;
    bitmap_.data_size=bitmap_.header.w*bitmap_.header.h*2;
    bitmap_.data=reinterpret_cast<const uint8_t*>(pixels);
    auto *image=lv_image_create(parent);
    lv_image_set_src(image,&bitmap_);
    lv_obj_set_pos(image,fullSize ? 0 : 32,fullSize ? 0 : 26);
}
} // namespace openosc::ui
