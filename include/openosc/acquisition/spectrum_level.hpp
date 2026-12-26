#pragma once
#include "openosc/acquisition/spectrum.hpp"
#include <algorithm>
#include <cmath>

namespace openosc::scope {
// Absolute FFT levels (dBV, dBu). The plot stays the dBFS one: 0 dBFS is a tone of FullScaleCodes peak,
// whose RMS at the probe tip is FullScaleCodes · volts per code / √2. dBV and dBu shift that scale by a
// constant, so the trace, the waterfall colours and a level cursor's dB delta are the same as in dBFS.
// The RMS reading holds for a tone. Broadband noise spreads over the bins and reads lower per bin.
struct SpectrumLevel {
    static constexpr double FullScaleCodes=128;
    static constexpr double DbuReferenceVolts=0.7745966692414834; // √0.6 V: 1 mW into 600 Ω.
    // The window's equivalent noise bandwidth in bins, (c0² + c1²/2 + c2²/2) / c0² of its cosine terms.
    static constexpr double NoiseBandwidth[4]={1,1.5,1.3628257887517147,1.7267573696145124};
    // Bins on each side of the peak that hold a tone's main lobe wherever it falls between two bins.
    // Rectangular has no lobe to speak of: its sidelobes fall 6 dB an octave, so it takes more of them.
    static constexpr unsigned Span[4]={3,2,2,3};

    // A scale that names volts (dBV, dBu).
    static constexpr bool absolute(SpectrumScale s) { return s==SpectrumScale::Dbv || s==SpectrumScale::Dbu; }
    static double tipVoltsPerCode(const ChannelMetadata &input) {
        if (!input.calibrated || !input.probeDenominator) return 0;
        const double factor=input.voltsPerCode*input.probeNumerator/input.probeDenominator;
        return factor>0 && std::isfinite(factor) ? factor : 0;
    }
    // The scale the labels can use: dBFS for dBV or dBu without a calibrated channel (voltsPerCode 0).
    static constexpr SpectrumScale shown(SpectrumScale s,double voltsPerCode) {
        return absolute(s) && !(voltsPerCode>0) ? SpectrumScale::Dbfs : s;
    }
    // For this input: dBV and dBu name volts, so a current probe's channel reads in dBFS too (GitHub #324).
    static SpectrumScale shown(SpectrumScale s,const ChannelMetadata &input) {
        return shown(s,input.probeKind==ProbeKind::Voltage ? tipVoltsPerCode(input) : 0.0);
    }
    // A calibrated channel's linear levels, a tone's peak at the probe tip.
    static constexpr const char *peakUnit(ProbeKind probe) { return probe==ProbeKind::Current ? "Apk" : "Vpk"; }
    static constexpr const char *unit(SpectrumScale s) {
        return s==SpectrumScale::Dbv ? "dBV" : s==SpectrumScale::Dbu ? "dBu" : "dBFS";
    }
    // dB to add to a dBFS value for scale `s`: 0 for dBFS and for an uncalibrated channel.
    // voltsPerCode: at the probe tip (the channel's volts per code times its probe ratio).
    static double offset(SpectrumScale s,double voltsPerCode) {
        if (shown(s,voltsPerCode)==SpectrumScale::Dbfs || !absolute(s)) return 0;
        const double dbv=20*std::log10(FullScaleCodes*voltsPerCode/std::sqrt(2.0));
        return s==SpectrumScale::Dbu ? dbv-20*std::log10(DbuReferenceVolts) : dbv;
    }
    // A tone's peak amplitude in codes from the power in the bins round peakBin, so that a tone between
    // two bins reads as one on a bin (no scalloping loss). magnitudes: Spectrum's corrected bins, where
    // a tone on a bin reads its peak amplitude. 0 without a peak. Bin 0 (DC) is left out.
    static float toneCodes(const float *magnitudes,unsigned bins,unsigned peakBin,SpectrumWindow window,
                           const float *dcCorrected=nullptr) {
        const unsigned w=unsigned(window);
        if (!magnitudes || !peakBin || peakBin>=bins || w>=4) return 0;
        const unsigned first=peakBin>Span[w] ? peakBin-Span[w] : 1, last=std::min(bins-1,peakBin+Span[w]);
        double power=0;
        for (unsigned k=first;k<=last;++k) {
            // A DC offset leaks into bins 1 and 2 through the window. Use the same corrected bins
            // as the peak detector, leaving the displayed magnitudes and WAV:SPEC? untouched.
            const double amplitude=dcCorrected && k<=2 ? dcCorrected[k-1] : magnitudes[k];
            power+=amplitude*amplitude;
        }
        return float(std::sqrt(power/NoiseBandwidth[w]));
    }
    static double dbfs(double codes) { return 20*std::log10(std::max(codes,1e-6)/FullScaleCodes); }
};
} // namespace openosc::scope
