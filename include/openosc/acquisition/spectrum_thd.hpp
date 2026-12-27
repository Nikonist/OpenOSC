#pragma once
#include "openosc/acquisition/spectrum.hpp"
#include <cmath>

namespace openosc::scope {
// Centers of the available FFT bins inside 20 Hz to 20 kHz, excluding DC and the FFT edge.
struct SpectrumBand {
    static constexpr double LowHz=20, HighHz=20000;
    unsigned first=0,last=0;
    double bottomHz=0,topHz=0;
    bool valid() const { return first && last>=first; }
    static SpectrumBand of(const SpectrumResult &,SpectrumWindow);
    // The band's RMS, as the amplitude of a tone of that RMS, so that SpectrumLevel::dbfs and offset
    // give its level: the noise level with no tone resolved (for example, an amplifier's input shorted).
    // 0 without a band. Arguments as SpectrumThd::estimate's.
    float noiseCodes(const float *magnitudes,SpectrumWindow,const float *dcCorrected=nullptr) const;
};
// Total harmonic distortion of the FFT's peak (GitHub #385): the RMS of H2..highestHarmonic over the
// fundamental's, from one Spectrum result's corrected magnitudes. Each tone's power is its energy in the
// window's main lobe, divided by the lobe's modelled share and net of the floor of the bins beside it,
// so a tone between bins reads as one on a bin. Noise and spurs outside the harmonics are left out.
// THD+N: everything but the fundamental in SpectrumBand (harmonics, noise, spurs) over the fundamental,
// as RMS. Each bin is net of the fundamental's modelled leakage; the bins of the fundamental's span and floor rings
// hold the mean of the bins beside them. SINAD is -20 log10 of it.
struct SpectrumThd {
    static constexpr uint8_t MaximumHarmonic=5;
    float percent=0;
    uint8_t highestHarmonic=0; // The last of the contiguous harmonics measured; 0 without a reading.
    static constexpr int CentreSteps=1<<15;
    int16_t centreOffset=0; // The fundamental's centre from peakBin, in 1/CentreSteps bin (within half a bin).
    float noiseCodes=0; // Band level without a resolved peak.
    float noisePercent=0; // THD+N over SpectrumBand; 0 without a reading.
    bool valid() const { return highestHarmonic>=2; }
    bool noiseValid() const { return noisePercent>0; }
    float sinad() const { return noiseValid() ? -20.f*std::log10(noisePercent*.01f) : 0; }
    // Where harmonic h of the measured result is, between bins too.
    double harmonicBin(const SpectrumResult &r,unsigned h) const { return h*(r.peakBin+double(centreOffset)/CentreSteps); }
    // The last harmonic a readout includes: THD's highest, for THD+N and SINAD the last measured one inside
    // SpectrumBand. 0 for none, or without that reading.
    unsigned lastHarmonic(const SpectrumResult &,SpectrumWindow,SpectrumDistortion) const;
    // magnitudes: the result's bins (SpectrumStorage::amplitude); window: the one they were taken with;
    // dcCorrected: bins 1, 2 without the offset's leak (SpectrumStorage::bandLobe), or null.
    // No reading when the peak is too close to DC, H2 is past the shown band, the fundamental is weak,
    // not one clean tone, at the ADC's full scale, or may itself be a harmonic of a weaker tone; and with
    // the Rectangular window, unless the fundamental is on a bin. THD+N also needs the fundamental in
    // SpectrumBand and a window whose far sidelobes fall away: not Hamming.
    static SpectrumThd estimate(const SpectrumResult &,const float *magnitudes,SpectrumWindow,
                                const float *dcCorrected=nullptr,bool withNoise=true);
};
} // namespace openosc::scope
