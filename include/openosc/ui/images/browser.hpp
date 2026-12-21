#pragma once
#include "openosc/screenshot/bitmap_layout.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/generator_preview.hpp"
#include "openosc/ui/components/menu_palette.hpp"

namespace openosc::ui {
// A page of a file list (the screenshots, the DMM sessions): its names, an optional value a row, and
// what an empty list says.
struct ImageList {
    static constexpr unsigned Rows=5;
    const char *names[Rows]{};
    const char *values[Rows]{};
    unsigned visible=0,selected=0,first=0,total=0;
    // empty: what an empty list says (null: "No screenshots"); location: none, the screenshots' directory.
    const char *empty=nullptr, *location=nullptr;
    // The AWG list (GitHub #666): the selected row's whole name (`title`: a long one cut short in its
    // row), then the file's waveform, in a frame beside narrower rows; `location` under the rows.
    // `codes` (its `points` DAC codes) are read while list() draws; `note` stands under them, or alone
    // when the file cannot load. Neither yet: the file is not read (or a folder is selected).
    struct Waveform {
        bool shown=false;
        const char *title=nullptr;
        const uint16_t *codes=nullptr;
        unsigned points=0;
        const char *note=nullptr;
    } waveform;
};
class ImageBrowserView {
public:
    // Both the editor and the file list replace the menu contents, so they share its preview.
    explicit ImageBrowserView(GeneratorPreview &preview) : waveform_(preview) {}
    void list(lv_obj_t *parent,const MenuPalette &palette,const ImageList &images);
    // keys: the live keys in one line (SoftKeys::line), in the fitted view's header.
    void preview(lv_obj_t *parent,const MenuPalette &palette,const char *name,const uint16_t *pixels, bool fullSize = false, const char *keys = "");
private:
    // The waveform's frame right of the rows, over their height; its curve under 50 px (GeneratorPreview),
    // at least MinimumCurve under a long name. The AWG list's folder under the rows, at LocationY.
    static constexpr int WaveformX=184,WaveformY=32,WaveformWidth=112,WaveformHeight=128,CurveHeight=48,MinimumCurve=24,TitleLines=4;
    static constexpr int LocationY=32+ImageList::Rows*26;
    void waveform(lv_obj_t *parent,const MenuPalette &palette,const ImageList::Waveform &waveform);
    lv_image_dsc_t bitmap_{};
    // The AWG file's curve: created again with each list (a rebuilt menu deletes the object and its
    // buffer), drawn from the codes into that buffer at once.
    GeneratorPreview &waveform_;
};
} // namespace openosc::ui
