#pragma once
#include "openosc/acquisition/spectrum.hpp"

namespace openosc::scope {
// The audio band of THD+N and the noise level: 20 Hz to 20 kHz, cut to the FFT's band. Bins from the
// first past DC's lobe (SpectrumPeak::First) and from 20 Hz, to the last before the band's edge bin
// (SpectrumPeak::find) and to 20 kHz. topHz: 20 kHz when the band reaches it, else its last bin's.
struct SpectrumBand {
    static constexpr double LowHz=20, HighHz=20000;
    unsigned first=0,last=0;
    double topHz=0;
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
    float noisePercent=0; // THD+N over SpectrumBand; 0 without a reading.
    bool valid() const { return highestHarmonic>=2; }
    bool noiseValid() const { return noisePercent>0; }
    float sinad() const; // dB, from noisePercent.
    // magnitudes: the result's bins (SpectrumStorage::amplitude); window: the one they were taken with;
    // dcCorrected: bins 1, 2 without the offset's leak (SpectrumStorage::lobe), or null.
    // No reading when the peak is too close to DC, H2 is past the shown band, the fundamental is weak,
    // not one clean tone, at the ADC's full scale, or may itself be a harmonic of a weaker tone; and with
    // the Rectangular window, unless the fundamental is on a bin. THD+N also needs the fundamental in
    // SpectrumBand and a window whose far sidelobes fall away: not Hamming.
    static SpectrumThd estimate(const SpectrumResult &,const float *magnitudes,SpectrumWindow,
                                const float *dcCorrected=nullptr);
};
} // namespace openosc::scope
