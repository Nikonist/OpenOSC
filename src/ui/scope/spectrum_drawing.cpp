#include "openosc/ui/scope/painter.hpp"
#include "openosc/acquisition/spectrum_level.hpp"
#include "openosc/data/decimal.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/scope/format.hpp"
#include "openosc/ui/scope/display_scale.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include <algorithm>
#include <cstdio>

namespace openosc::plot {
namespace {
// A row of a plot `from` + 1 rows high in one of `to` + 1.
constexpr int scaledRow(int y, int from, int to) { return (y * to + from / 2) / from; }
__attribute__((noinline)) void drawScaledSpectrum(lv_layer_t *layer, const lv_area_t &area, const Trace &fft,
                                                  unsigned width, int fromHeight, int toHeight, uint32_t color,
                                                  Statistics &statistics) {
    const int fromSpan = fromHeight - 1, toSpan = toHeight - 1;
    Path path(layer, area, color, LV_OPA_COVER, 1, statistics);
    for (unsigned x = 0; x < width; ++x) {
        const int y = fft.columns[x].last;
        if (y == Missing) path.gap();
        else path.vertex(x, scaledRow(y, fromSpan, toSpan));
    }
}
} // namespace

void Painter::unavailable() {
    const int width=model_.viewport().width,height=model_.viewport().height;
    const auto policy=ui::TextPolicy::faces(ui::Elements::font(12),ui::Elements::font(11));
    const auto message=ui::TextFit::choose(ui::TextCandidates::of(TextId::PlotFftUnavailable),policy,width-8,LabelBox::Height);
    const int rows = height - noteHeight_;
    if (message.fits() && rows >= LabelBox::Height)
        text(message.text,4,noteHeight_ + std::min(18,rows-LabelBox::Height),palette_.readout,message.width+2,true,message.face ? 11 : 12);
}
int Painter::spectrumCaption(const char *prefix, char *label, size_t capacity, int room, unsigned &size) const {
    constexpr const char *windows[]={"Rect","Hann","Hamming","Blackman"};
    const auto &options=model_.options().spectrum;
    const unsigned channelNumber=palette_.view.number(options.channel), count=model_.spectrum().count;
    const char *coupling=DisplayScale::coupling(model_.metadata().channels[options.channel]);
    std::snprintf(label,capacity,"%sCH%u %s %s N%u",prefix,channelNumber,coupling,windows[unsigned(options.window)],count);
    // The square plot in a decoder split is narrower than the full FFT caption at 12 px.
    size=12;
    int w=ui::Elements::textWidth(label)+2;
    if (w>room) {
        size=11;
        w=ui::Elements::textWidth(label,size)+2;
        if (w>room) {
            std::snprintf(label,capacity,"%sCH%u %s N%u",prefix,channelNumber,coupling,count);
            w=ui::Elements::textWidth(label,size)+2;
        }
    }
    return w<=room ? w : 0;
}
void Painter::harmonicMarkers() {
    const auto &labels = spectrumLabels_;
    const auto &storage = model_.storage();
    if (labels.thd.empty() || !storage.fft.enabled) return; // No readout on show, or no trace.
    const auto &options = model_.options().spectrum;
    const auto &result = model_.spectrum();
    const auto measurement = model_.spectrumThd();
    const unsigned last = measurement.lastHarmonic(result, options.window, options.readout());
    if (last < 2) return;
    const auto column = [&](unsigned harmonic) { return model_.spectrumColumn(measurement.harmonicBin(result, harmonic)); };
    constexpr int Half = SpectrumLabels::MarkerHalf, Tags = sizeof cursorTags_ / sizeof *cursorTags_;
    if (column(2) - column(1) < 2 * Half + 2) return; // They would run together: zoomed in, they show.
    LabelBox others[Tags + 2];
    for (int i = 0; i < Tags; ++i) others[i] = {cursorTags_[i].x, cursorTags_[i].y, 14};
    for (unsigned c = 0; c < 2; ++c)
        if (storage.traces[c].enabled && storage.traces[c].adcClipped) others[Tags + c] = clipBox(c);
    const int width = model_.viewport().width, span = model_.viewport().height - 1;
    // Under Y-T the bottom row is the AVG mark's, the scales' and the clip arrows'.
    const int bottom = labels.height - (model_.options().mode == Mode::SpectrumOverlay ? LabelBox::Height : 0);
    for (unsigned h = 2; h <= last; ++h) {
        const double at = column(h);
        if (at < Half || at >= width - Half) continue; // Whole within the plot.
        const int x = int(at);
        int y = storage.fft.columns[x].last;
        if (y == Missing) continue;
        for (const int beside : {x - 1, x + 1}) // The peak's top may round to the next column.
            if (storage.fft.columns[beside].last != Missing) y = std::min<int>(y, storage.fft.columns[beside].last);
        const int end = x - Half < foot_.right ? std::min<int>(bottom, foot_.top) : bottom;
        const int tip = labels.markerY(x, scaledRow(y, span, labels.height - 1), end, others);
        if (tip == SpectrumLabels::NoMarker) continue;
        const int16_t base = int16_t(tip - SpectrumLabels::MarkerHeight);
        triangle({int16_t(x - Half), base}, {int16_t(x + Half), base}, {int16_t(x), int16_t(tip)}, palette_.readout);
    }
}
void Painter::spectrum() {
    const auto &result=model_.spectrum();
    const auto &options=model_.options().spectrum;
    const bool overlay = model_.options().mode == Mode::SpectrumOverlay;
    const int width = model_.viewport().width, fullHeight = model_.viewport().height;
    const int height = fullHeight - (overlay ? bottomInset_ : 0);
    if (!result.valid) { unavailable(); return; }
    const auto color=palette_.channel(options.channel);
    const uint32_t traceClr = overlay ? palette_.math : color;
    if (height > 1 && height < fullHeight) {
        if (model_.storage().fft.enabled)
            drawScaledSpectrum(layer_, area_, model_.storage().fft, width, fullHeight, height, traceClr, model_.statistics());
    } else {
        trace(model_.storage().fft, traceClr, 255, 1, Style::Vectors);
    }
    if (width<140 || height-noteHeight_<60) return;
    char label[64],value[32];
    unsigned labelSize=12;
    int w=spectrumCaption("FFT ",label,sizeof label,width-6,labelSize);
    if (!w) w=ui::Elements::textWidth(label,labelSize)+2; // The short caption, as before.
    char low[24],high[24];
    Format::quantity(model_.spectrumFrequency(0),"Hz",low,sizeof low);
    Format::quantity(model_.spectrumFrequency(1000),"Hz",high,sizeof high);
    const int lw=ui::Elements::textWidth(low)+2,hw=ui::Elements::textWidth(high)+2;
    const bool dbfs=scope::logarithmic(options.scale);
    const auto &channel=model_.metadata().channels[options.channel];
    const double factor=scope::SpectrumLevel::tipVoltsPerCode(channel);
    if (!dbfs) Format::quantity(result.maximum/.85*(factor>0 ? factor : 1),factor>0 ? scope::SpectrumLevel::peakUnit(channel.probeKind) : "cnt",value,sizeof value,3);
    // The dB ends: "0" and "-80" in dBFS, the same lines' levels at the probe tip in dBV or dBu.
    char top[24]="0",bottom[24]="-80";
    int levelTop=0,levelBottom=0;
    const auto shown=scope::SpectrumLevel::shown(options.scale,channel);
    if (dbfs && shown!=scope::SpectrumScale::Dbfs) {
        const double offset=scope::SpectrumLevel::offset(shown,factor);
        char number[16];
        Decimal::fixed(offset,1,number,sizeof number);
        std::snprintf(top,sizeof top,"%s%s",number,scope::SpectrumLevel::unit(shown));
        Decimal::fixed(offset-80,1,bottom,sizeof bottom);
        levelTop=ui::Elements::textWidth(top)+2;
        levelBottom=ui::Elements::textWidth(bottom)+2;
    }
    char thd[56];
    const unsigned thdSize = width < 180 ? 11 : 12;
    const auto &plot = model_.options();
    const bool thdAtFoot = plot.mode == Mode::Spectrum ||
        (plot.averaging == 1 && (plot.cursors.time || plot.cursors.voltage));
    int tw = 0;
    if (options.thd) {
        const auto measurement = model_.spectrumThd();
        const auto readout = options.readout();
        char number[20];
        if (readout == scope::SpectrumDistortion::Thd) {
            if (measurement.valid()) {
                Decimal::fixed(measurement.percent, 2, number, sizeof number);
                if (measurement.highestHarmonic == 2)
                    std::snprintf(thd, sizeof thd, "THD %s%% H2", number);
                else
                    std::snprintf(thd, sizeof thd, "THD %s%% H2-H%u", number, unsigned(measurement.highestHarmonic));
            } else {
                std::snprintf(thd, sizeof thd, "THD --");
            }
        } else {
            // THD+N and SINAD over the available audio bins; with no tone, the band's noise level.
            const bool sinad = readout == scope::SpectrumDistortion::Sinad;
            const char *name = sinad ? "SINAD" : "THD+N";
            char lower[12] = "", upper[12] = "";
            const auto band = scope::SpectrumBand::of(result, options.window);
            if (band.valid()) {
                Format::quantity(band.bottomHz, "Hz", lower, sizeof lower, 3);
                Format::quantity(band.topHz, "Hz", upper, sizeof upper, 3);
            }
            const float noise = measurement.noiseCodes;
            if (measurement.noiseValid()) {
                if (sinad) Decimal::fixed(measurement.sinad(), 1, number, sizeof number);
                else Decimal::fixed(measurement.noisePercent, 2, number, sizeof number);
                std::snprintf(thd, sizeof thd, "%s %s%s %s-%s", name, number, sinad ? "dB" : "%", lower, upper);
            } else if (noise > 0) {
                Decimal::fixed(scope::SpectrumLevel::dbfs(noise) + scope::SpectrumLevel::offset(shown, factor), 1, number, sizeof number);
                std::snprintf(thd, sizeof thd, "N %s%s %s-%s", number, scope::SpectrumLevel::unit(shown), lower, upper);
            } else {
                std::snprintf(thd, sizeof thd, "%s --", name);
            }
        }
        tw = ui::Elements::textWidth(thd, thdSize) + 2;
    }
    // The top line: the frequency span on the sides and the FFT caption between them.
    spectrumLabels_=SpectrumLabels::of(width,height,w,lw,hw,dbfs,dbfs ? 0 : ui::Elements::textWidth(value)+2,noteHeight_,tw,thdAtFoot,
                                       levelTop,levelBottom);
    const auto &l=spectrumLabels_;
    text(label,l.caption.x,l.caption.y,color,w,true,labelSize);
    text(low,l.low.x,l.low.y,palette_.readout,lw,true);
    text(high,l.high.x,l.high.y,palette_.readout,hw,true);
    // Scale ends as bare numbers, see-through; the level cursors' tags keep clear of them (cursors()).
    text(dbfs ? top : value,l.top.x,l.top.y,palette_.readout,l.top.width,false);
    if (dbfs) text(bottom,l.bottom.x,l.bottom.y,palette_.readout,l.bottom.width,false);
    if (tw) text(thd,l.thd.x,l.thd.y,palette_.readout,tw,true,thdSize);
    if (model_.options().mode==Mode::Spectrum && (model_.options().cursors.time || model_.options().cursors.voltage)) cursors();
}
} // namespace openosc::plot
