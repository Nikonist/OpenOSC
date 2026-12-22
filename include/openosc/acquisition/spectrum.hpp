#pragma once
#include "openosc/acquisition/frame.hpp"

namespace openosc::scope {
enum class SpectrumWindow : uint8_t { Rectangular,Hann,Hamming,Blackman };
// Dbv and Dbu (SpectrumLevel) plot as Dbfs and relabel it in absolute levels at the probe tip.
enum class SpectrumScale : uint8_t { Linear,Dbfs,Dbv,Dbu };
constexpr unsigned SpectrumScales=4;
constexpr bool logarithmic(SpectrumScale s) { return s!=SpectrumScale::Linear; }
// The distortion readout while SpectrumOptions::thd is on (SpectrumThd).
enum class SpectrumDistortion : uint8_t { Thd,ThdN,Sinad };
constexpr unsigned SpectrumDistortions=3;
struct SpectrumOptions {
    SpectrumWindow window=SpectrumWindow::Hann;
    SpectrumScale scale=SpectrumScale::Dbfs;
    uint8_t channel=0;
    // Keep the option bytes aligned as before inside the plot settings.
    bool removeDc : 1;
    bool fullRate : 1;
    bool thd : 1;
    uint8_t distortion : 2; // SpectrumDistortion: the readout thd shows.
    // FFT averages (GitHub #335): 1 (Off), 4, 16 or 64 frames in the shown running power mean.
    uint8_t averages=1;
    constexpr SpectrumOptions() : removeDc(true), fullRate(false), thd(false), distortion(0) {}
    SpectrumDistortion readout() const { return SpectrumDistortion(distortion); }
    static constexpr bool validAverages(unsigned n) { return n==1 || n==4 || n==16 || n==64; }
    bool valid() const {
        return unsigned(window)<4 && unsigned(scale)<SpectrumScales && channel<2 && validAverages(averages) &&
               distortion<SpectrumDistortions;
    }
    // A change of logarithmic units only relabels the plot. Keep the waterfall rows and overlay trails.
    bool same(const SpectrumOptions &b) const {
        return window==b.window && logarithmic(scale)==logarithmic(b.scale) &&
               channel==b.channel && removeDc==b.removeDc && fullRate==b.fullRate;
    }
};
struct SpectrumResult {
    unsigned count=0,bins=0,peakBin=0,decimation=1;
    double binHz=0,peakHz=0;
    float peakCodes=0,maximum=0;
    bool valid=false,hasPeak=false;
    uint8_t clipped=0; // Frames until the last rail hit leaves the selected averaging interval.
    uint32_t first=0; // First analyzed point in the record's chronological order.
    unsigned averaged=0; // Frames in the shown power mean (1 with FFT averages Off).
    float toneCodes=0; // Peak amplitude estimated from the main lobe, distinct from the single-bin peakCodes.
};
struct SpectrumStorage {
    // Exactly 2048 points: the one CMSIS-DSP real FFT length whose tables are linked.
    static constexpr unsigned Capacity=2048, MinimumCount=Capacity;
    // real: the windowed input (the FFT works in place on it), then this frame's magnitudes while they
    // join the mean; imaginary: the packed FFT output; amplitude: the shown magnitudes (their power mean).
    float real[Capacity];
    // The time-domain pass finishes before the FFT, including in overlay mode.
    // Only the packed transform output is transient. Keep the window and the
    // accumulated amplitudes intact for repeated and averaged transforms.
    struct Distributions {
        FrameView::Cursor::Histogram counts[2];
        uint8_t row[2][256];
        // Transient time-view raster data. A row index fits in a byte.
        uint16_t rowQ4[2][256];
        uint32_t strip[2][256], rows[256];
        // Short vector columns retain sample order for the segment dwell integral.
        int32_t delta[256];
        uint8_t codes[2][64];
    };
    static_assert(sizeof(Distributions) <= Capacity * sizeof(float));
    union {
        float imaginary[Capacity];
        Distributions distributions;
    };
    float weights[Capacity],amplitude[Capacity/2+1];
    SpectrumResult result;
    unsigned windowCount=0;
    SpectrumWindow cachedWindow=SpectrumWindow::Rectangular;
    float weightSum=0;
    float windowBins[3][2]{}; // The window's transform at bins 0..2 (re, im): an offset's share of them.
    float lobe[2]{}; // Bins 1, 2 without the offset's share (SpectrumPeak::lobe), averaged as amplitude.
    float bandLobe[2]{}; // Mean-removed low bins for power integration, including AC energy spread into bin 0.
};
class Spectrum {
public:
    // continuing: the frame follows the shown result's in the same context, so it joins its mean
    // (options.averages); otherwise the mean restarts with it.
    static bool calculate(SpectrumStorage &,const FrameView &,const SpectrumOptions &,bool continuing=false);
private:
    static void window(SpectrumStorage &,unsigned,SpectrumWindow);
    static bool transform(SpectrumStorage &,unsigned);
};
} // namespace openosc::scope
