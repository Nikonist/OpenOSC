// THD, THD+N and the noise level of the FFT (src/acquisition/spectrum_thd.cpp) on one-sided spectra of 2048 samples,
// scaled as Spectrum scales them: 2 / sum(weights), a sine of amplitude A codes reading A on its bin.
#include "openosc/acquisition/spectrum_thd.hpp"
#include "openosc/acquisition/spectrum_level.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <unity.h>

using openosc::scope::SpectrumBand;
using openosc::scope::SpectrumDistortion;
using openosc::scope::SpectrumLevel;
using openosc::scope::SpectrumResult;
using openosc::scope::SpectrumThd;
using openosc::scope::SpectrumWindow;

namespace {
constexpr unsigned Count=2048, Bins=Count/2+1, Decimated=Count*3/8+1;
constexpr double Pi=3.14159265358979323846;
const SpectrumWindow Windows[]={SpectrumWindow::Rectangular,SpectrumWindow::Hann,SpectrumWindow::Hamming,SpectrumWindow::Blackman};
const char *const Names[]={"Rectangular","Hann","Hamming","Blackman"};
float amplitude[Bins],lowBins[2];
double cosine[Count], sine[Count];
uint32_t seed=1;
double noise() { seed=seed*1664525U+1013904223U; return double(seed>>8)/double(1U<<24)-.5; }
double weight(SpectrumWindow w,unsigned i) {
    const double a=2*Pi*i/(Count-1); // Symmetric, as Spectrum::window.
    switch (w) {
    case SpectrumWindow::Rectangular: return 1;
    case SpectrumWindow::Hann: return .5-.5*std::cos(a);
    case SpectrumWindow::Hamming: return .54-.46*std::cos(a);
    default: return .42-.5*std::cos(a)+.08*std::cos(2*a);
    }
}
struct Harmonic { unsigned order; double amplitude, phase; };
struct Signal {
    double bin=100.3; // The fundamental's frequency in bins.
    double amplitude=100; // Codes.
    std::vector<Harmonic> harmonics;
    double noise=0; // Uniform, codes peak to peak.
    bool quantize=false; // To integer codes, clipped to the ADC's -128..127.
    double extra=0, extraBin=0; // A tone that is no harmonic.
};
// The record, its mean removed (Spectrum's removeDc), windowed; the magnitudes up to Nyquist.
void spectrum(SpectrumWindow w,const Signal &s) {
    static double x[Count];
    if (cosine[1]==0) for (unsigned i=0;i<Count;++i) { cosine[i]=std::cos(2*Pi*i/Count); sine[i]=std::sin(2*Pi*i/Count); }
    seed=12345;
    double mean=0,sum=0;
    for (unsigned i=0;i<Count;++i) {
        double v=s.amplitude*std::sin(2*Pi*s.bin*i/Count+.7)+s.extra*std::sin(2*Pi*s.extraBin*i/Count)+s.noise*noise();
        for (const auto &h : s.harmonics) v+=h.amplitude*std::sin(2*Pi*h.order*s.bin*i/Count+h.phase);
        if (s.quantize) v=std::clamp(std::round(v),-128.,127.);
        x[i]=v; mean+=v;
    }
    // Provide the two bins after removing the offset. Use the known zero DC
    // of this synthetic input as an independent reference for the band sum.
    for (unsigned k=1;k<=2;++k) {
        double re=0,im=0,gain=0;
        for (unsigned i=0;i<Count;++i) {
            const double v=weight(w,i);
            re+=x[i]*v*cosine[(k*i)%Count]; im-=x[i]*v*sine[(k*i)%Count];
            gain+=v;
        }
        lowBins[k-1]=float(2*std::hypot(re,im)/gain);
    }
    mean/=Count;
    for (unsigned i=0;i<Count;++i) { x[i]=(x[i]-mean)*weight(w,i); sum+=weight(w,i); }
    for (unsigned k=0;k<Bins;++k) {
        double re=0,im=0;
        for (unsigned i=0,a=0;i<Count;++i,a=(a+k)%Count) { re+=x[i]*cosine[a]; im-=x[i]*sine[a]; }
        amplitude[k]=float(std::sqrt(re*re+im*im)*(k==0 || k==Count/2 ? 1 : 2)/sum);
    }
}
// The result Spectrum reports: its peak the largest bin past DC's lobe and short of the band's last bin.
SpectrumResult result(unsigned bins=Bins,double binHz=1) {
    SpectrumResult r;
    r.valid=true; r.count=Count; r.bins=bins; r.binHz=binHz;
    for (unsigned k=3;k+1<bins;++k) if (amplitude[k]>amplitude[r.peakBin]) r.peakBin=k;
    r.hasPeak=r.peakBin!=0; r.peakHz=r.peakBin;
    return r;
}
SpectrumThd thd(SpectrumWindow w,const Signal &s,unsigned bins=Bins) {
    spectrum(w,s);
    return SpectrumThd::estimate(result(bins),amplitude,w);
}
// Rectangular reads only a fundamental on a bin: the bin it is tested on there.
double onBin(SpectrumWindow w,double bin) { return w==SpectrumWindow::Rectangular ? std::round(bin) : bin; }
// The true THD of s up to `highest`.
double expected(const Signal &s,unsigned highest) {
    double power=0;
    for (const auto &h : s.harmonics) if (h.order<=highest) power+=h.amplitude*h.amplitude;
    return 100*std::sqrt(power)/s.amplitude;
}
void assertReading(SpectrumWindow w,const Signal &s,double tolerance,unsigned highest=5,unsigned bins=Bins) {
    const SpectrumThd t=thd(w,s,bins);
    const double want=expected(s,highest);
    char message[160];
    std::snprintf(message,sizeof message,"%s, f %.3f: %.5f%% (H%u), expected %.5f%% (H%u)",
                  Names[unsigned(w)],s.bin,t.percent,t.highestHarmonic,want,highest);
    TEST_ASSERT_TRUE_MESSAGE(t.valid(),message);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(highest,t.highestHarmonic,message);
    TEST_ASSERT_TRUE_MESSAGE(std::fabs(t.percent-want)<=tolerance,message);
}
void assertInvalid(SpectrumWindow w,const Signal &s,const char *what,unsigned bins=Bins) {
    const SpectrumThd t=thd(w,s,bins);
    char message[160];
    std::snprintf(message,sizeof message,"%s, %s: %.5f%% (H%u)",Names[unsigned(w)],what,t.percent,t.highestHarmonic);
    TEST_ASSERT_FALSE_MESSAGE(t.valid(),message);
}
}

void setUp() {}
void tearDown() {}

// A pure tone anywhere between bins: only the window model's and the DFT's rounding remain.
void test_a_pure_tone_reads_near_zero() {
    for (auto w : Windows)
        for (double bin : {100.,100.25,100.5,137.37,200.8}) {
            Signal s; s.bin=onBin(w,bin);
            assertReading(w,s,.002);
        }
}

// H2..H5 in a known mix, the fundamental on and between bins, in every window.
void test_a_known_harmonic_mix() {
    for (auto w : Windows)
        for (double bin : {64.,64.5,101.3,150.77}) {
            Signal s; s.bin=onBin(w,bin);
            s.harmonics={{2,1,.3},{3,.5,1.9},{4,.2,-.4},{5,.1,2.6}};
            assertReading(w,s,.01*expected(s,5)+.01);
        }
}

// Single harmonics from 10 % to 0.1 %: the reading scales with them.
void test_single_harmonic_levels() {
    for (auto w : Windows)
        for (unsigned order : {2u,3u,5u})
            for (double level : {10.,1.,.1}) {
                Signal s; s.bin=onBin(w,87.6); s.harmonics={{order,level,1.1}};
                assertReading(w,s,.01*level+.005);
            }
}

// Rectangular leakage beats with harmonics between bins: a fundamental off its bin is no reading.
void test_rectangular_reads_only_a_fundamental_on_a_bin() {
    for (double bin : {64.03,64.5,100.25,137.37}) {
        Signal s; s.bin=bin; s.harmonics={{3,1,.4}};
        assertInvalid(SpectrumWindow::Rectangular,s,"between bins");
    }
    Signal coherent; coherent.bin=64; coherent.harmonics={{3,1,.4}}; coherent.noise=.5;
    assertReading(SpectrumWindow::Rectangular,coherent,.02);
}

// The closest fundamental each window allows: neighbouring harmonics share no bins.
void test_adjacent_harmonics_at_the_closest_spacing() {
    const double closest[]={10.,10.,32.,12.};
    for (auto w : Windows)
        for (double offset : {0.,.37,.5}) {
            Signal s; s.bin=onBin(w,closest[unsigned(w)]+offset);
            s.harmonics={{2,2,.3},{3,1,1.9},{4,.5,-.4},{5,.3,2.6}};
            assertReading(w,s,.02*expected(s,5)+.02);
        }
}

// Closer to DC the spans and floors of neighbouring tones overlap, or Hamming's image leaks into them.
void test_a_fundamental_close_to_dc_is_no_reading() {
    const double closest[]={10.,10.,32.,12.};
    for (auto w : Windows)
        for (double bin : {4.,6.5,closest[unsigned(w)]-1}) {
            Signal s; s.bin=bin; s.harmonics={{2,1,.3}};
            assertInvalid(w,s,"close to DC");
        }
}

// Harmonics past the band (decimation's shown 769 bins, or Nyquist) are left out, from the first missing one.
void test_the_band_limits_the_harmonics() {
    const std::vector<Harmonic> mix={{2,1,.3},{3,.5,1.9},{4,.2,-.4},{5,.1,2.6}};
    for (auto w : Windows) {
        Signal s; s.bin=onBin(w,300.4); s.harmonics=mix;
        assertReading(w,s,.01,3);
        assertReading(w,s,.01,2,Decimated);
        Signal high; high.bin=onBin(w,400.3); high.harmonics=mix;
        assertInvalid(w,high,"H2 past the band",Decimated);
    }
    Signal edge; edge.bin=200.2; edge.harmonics=mix;
    assertReading(SpectrumWindow::Hann,edge,.01,3,Decimated); // H4 at 801: past 769.
    // H2's span and floor ring (Hann: 2 + 3 bins) must end short of the band's last bin.
    Signal fits; fits.bin=(Decimated-2-2-3)/2.; fits.harmonics={{2,1,.3}};
    assertReading(SpectrumWindow::Hann,fits,.01,2,Decimated);
    Signal tight=fits; tight.bin+=1;
    assertInvalid(SpectrumWindow::Hann,tight,"H2's ring past the band",Decimated);
}

// 8-bit codes with a little dither: the floor beside each harmonic is taken out of it. Quantizing a tone
// distorts it at about -70 dB; harmonics well above that read within a few percent.
void test_the_floor_of_a_quantized_record() {
    for (auto w : Windows) {
        Signal pure; pure.bin=onBin(w,97.31); pure.amplitude=110; pure.quantize=true; pure.noise=1;
        const SpectrumThd t=thd(w,pure);
        TEST_ASSERT_TRUE_MESSAGE(t.valid(),Names[unsigned(w)]);
        TEST_ASSERT_TRUE_MESSAGE(t.percent<.05,Names[unsigned(w)]);
        for (double level : {.3,1.,3.}) {
            Signal s=pure; s.harmonics={{3,level*1.1,.4}};
            assertReading(w,s,.03*expected(s,5)+.03);
        }
    }
}

// A sine that reaches the ADC's ends is no reading; a large one short of them still reads.
void test_a_clipped_sine_is_no_reading() {
    for (auto w : Windows) {
        Signal clipped; clipped.bin=73; clipped.amplitude=150; clipped.quantize=true;
        assertInvalid(w,clipped,"clipped");
        Signal touching=clipped; touching.amplitude=128.5;
        assertInvalid(w,touching,"at full scale");
        Signal large=clipped; large.amplitude=120; large.harmonics={{3,2.4,.2}};
        assertReading(w,large,.02);
    }
}

// A fundamental near the floor cannot show its harmonics.
void test_a_weak_fundamental_is_no_reading() {
    for (auto w : Windows) {
        Signal s; s.bin=onBin(w,120.3); s.amplitude=.5; s.noise=8; s.harmonics={{2,.05,0}};
        assertInvalid(w,s,"weak");
    }
}

// The largest tone may be H2 or H3 of a weaker fundamental: then no reading.
void test_a_harmonic_stronger_than_its_fundamental_is_no_reading() {
    for (auto w : Windows) {
        Signal second; second.bin=onBin(w,40.3); second.amplitude=10; second.harmonics={{2,50,.5},{3,5,1}};
        assertInvalid(w,second,"H2 strongest");
        Signal third; third.bin=onBin(w,40.3); third.amplitude=10; third.harmonics={{3,50,.5}};
        assertInvalid(w,third,"H3 strongest");
    }
}

// A tone at half the peak's frequency: at -34 dBc it may be the fundamental, at -50 dBc it is left out.
void test_a_subharmonic_over_minus_40_dbc_is_no_reading() {
    for (auto w : Windows) {
        Signal s; s.bin=onBin(w,80.6); s.harmonics={{2,1,.3}}; s.extraBin=s.bin/2;
        s.extra=2;
        assertInvalid(w,s,"a subharmonic at -34 dBc");
        s.extra=.3;
        assertReading(w,s,.01);
    }
}

// Two tones closer than the lobe are no one fundamental.
void test_an_unresolved_pair_is_no_reading() {
    for (auto w : Windows) {
        Signal s; s.bin=onBin(w,150.2); s.extra=40; s.extraBin=s.bin+1.2;
        assertInvalid(w,s,"two tones");
    }
}

// A tone that is no harmonic, away from them all, leaves the reading alone.
void test_a_spur_between_harmonics_is_left_out() {
    for (auto w : Windows) {
        Signal s; s.bin=onBin(w,90.3); s.harmonics={{2,1,.3}}; s.extra=2; s.extraBin=225;
        assertReading(w,s,.01);
    }
}

// THD+N of s in a band of bins first..last: its harmonics there and uniform noise of s.noise codes peak
// to peak, whose power 2 sigma^2 in amplitude squared spreads evenly over Count/2 bins.
double expectedNoise(const Signal &s,unsigned first,unsigned last) {
    double power=0;
    for (const auto &h : s.harmonics) if (h.order*s.bin>=first && h.order*s.bin<=last) power+=h.amplitude*h.amplitude;
    power+=2*s.noise*s.noise/12*(last-first+1)/(Count/2);
    return 100*std::sqrt(power)/s.amplitude;
}
void assertNoise(SpectrumWindow w,const Signal &s,double relative,unsigned bins=Bins,double binHz=1) {
    spectrum(w,s);
    const SpectrumResult r=result(bins,binHz);
    const SpectrumThd t=SpectrumThd::estimate(r,amplitude,w);
    const SpectrumBand band=SpectrumBand::of(r,w);
    const double want=expectedNoise(s,band.first,band.last);
    char message[160];
    std::snprintf(message,sizeof message,"%s, f %.3f: THD+N %.5f%%, expected %.5f%%",Names[unsigned(w)],s.bin,t.noisePercent,want);
    TEST_ASSERT_TRUE_MESSAGE(t.noiseValid(),message);
    TEST_ASSERT_TRUE_MESSAGE(std::fabs(t.noisePercent-want)<=relative*want+.002,message);
}
const SpectrumWindow NoiseWindows[]={SpectrumWindow::Rectangular,SpectrumWindow::Hann,SpectrumWindow::Blackman};

// Harmonics alone: THD+N is their THD, between bins too, with the fundamental's skirt taken out.
void test_thd_plus_noise_of_harmonics_alone() {
    for (auto w : NoiseWindows)
        for (double bin : {100.,100.25,100.5,137.8}) {
            Signal s; s.bin=onBin(w,bin); s.harmonics={{2,1,.3},{3,.5,1.1},{5,.2,2}};
            assertNoise(w,s,.01);
            Signal pure; pure.bin=s.bin;
            spectrum(w,pure);
            const SpectrumThd t=SpectrumThd::estimate(result(),amplitude,w);
            TEST_ASSERT_TRUE_MESSAGE(t.percent<.001 && t.noisePercent<.005,Names[unsigned(w)]);
        }
}

// Broadband noise reads its RMS over the band, alone and with harmonics.
void test_thd_plus_noise_of_known_noise() {
    for (auto w : NoiseWindows)
        for (double level : {2.,6.}) {
            Signal s; s.bin=onBin(w,97.31); s.noise=level;
            assertNoise(w,s,.05);
            s.harmonics={{2,.8,.4},{3,.4,.9}};
            assertNoise(w,s,.05);
        }
}

// The quantized record of a large sine reads near the 8-bit SINAD of its level.
void test_sinad_of_a_quantized_record() {
    for (auto w : NoiseWindows) {
        Signal s; s.bin=onBin(w,97.31); s.amplitude=120; s.quantize=true; s.noise=1;
        spectrum(w,s);
        const SpectrumThd t=SpectrumThd::estimate(result(),amplitude,w);
        // Codes rounded after uniform noise of 1 code: 1/12 + 1/12 of a code squared, over 1004 of 1024 bins.
        const double want=-20*std::log10(std::sqrt(2*(2./12)*1004/1024)/120);
        char message[96];
        std::snprintf(message,sizeof message,"%s: SINAD %.2f dB, expected %.2f dB",Names[unsigned(w)],t.sinad(),want);
        TEST_ASSERT_TRUE_MESSAGE(t.noiseValid(),message);
        TEST_ASSERT_TRUE_MESSAGE(std::fabs(t.sinad()-want)<.5,message);
    }
}

// Hamming reads THD but no THD+N; Rectangular reads neither off a bin.
void test_thd_plus_noise_windows() {
    Signal s; s.bin=100.3; s.harmonics={{2,1,.3}}; s.noise=1;
    spectrum(SpectrumWindow::Hamming,s);
    SpectrumThd t=SpectrumThd::estimate(result(),amplitude,SpectrumWindow::Hamming);
    TEST_ASSERT_TRUE(t.valid());
    TEST_ASSERT_FALSE(t.noiseValid());
    spectrum(SpectrumWindow::Rectangular,s);
    t=SpectrumThd::estimate(result(),amplitude,SpectrumWindow::Rectangular);
    TEST_ASSERT_FALSE(t.valid());
    TEST_ASSERT_FALSE(t.noiseValid());
}

// 20 Hz to 20 kHz: spurs outside are left out; a narrower FFT band ends at its last bin but one.
void test_the_audio_band() {
    for (auto w : NoiseWindows) {
        // 40 Hz bins: 20 kHz is bin 500. A spur at 24 kHz is left out; one at 16 kHz counts.
        Signal s; s.bin=onBin(w,50.3); s.harmonics={{2,1,.3}}; s.extra=3; s.extraBin=600;
        spectrum(w,s);
        SpectrumResult r=result(Decimated,40);
        SpectrumThd t=SpectrumThd::estimate(r,amplitude,w,lowBins);
        TEST_ASSERT_EQUAL_FLOAT(20000,SpectrumBand::of(r,w).topHz);
        TEST_ASSERT_EQUAL_UINT(500,SpectrumBand::of(r,w).last);
        TEST_ASSERT_FLOAT_WITHIN(.01,expected(s,5),t.noisePercent);
        s.extraBin=400;
        spectrum(w,s);
        t=SpectrumThd::estimate(r,amplitude,w,lowBins);
        TEST_ASSERT_FLOAT_WITHIN(.01,100*std::sqrt(1+9)/s.amplitude,t.noisePercent);
        // 1 Hz bins: bins below 20 Hz are left out.
        s.extraBin=10;
        spectrum(w,s);
        t=SpectrumThd::estimate(result(),amplitude,w);
        TEST_ASSERT_FLOAT_WITHIN(.01,expected(s,5),t.noisePercent);
        // 5 Hz bins: the band ends at bin 767, 3835 Hz.
        s.extra=0;
        spectrum(w,s);
        r=result(Decimated,5);
        t=SpectrumThd::estimate(r,amplitude,w,lowBins);
        TEST_ASSERT_EQUAL_FLOAT(3835,SpectrumBand::of(r,w).topHz);
        TEST_ASSERT_FLOAT_WITHIN(.01,expected(s,5),t.noisePercent);
        TEST_ASSERT_EQUAL_UINT(767,SpectrumBand::of(r,w).last);
        // A fundamental past 20 kHz reads THD but no THD+N.
        s.bin=onBin(w,120.3); // 200 Hz bins: 24 kHz; 20 kHz is bin 100.
        spectrum(w,s);
        r=result(Bins,200);
        t=SpectrumThd::estimate(r,amplitude,w,lowBins);
        TEST_ASSERT_TRUE(t.valid());
        TEST_ASSERT_FALSE(t.noiseValid());
    }
    SpectrumResult none;
    TEST_ASSERT_FALSE(SpectrumBand::of(none,SpectrumWindow::Hann).valid());
}

// No tone: the band's RMS as a tone's amplitude; bins 1, 2 from the offset-corrected lobe.
void test_the_noise_level() {
    for (auto w : Windows) {
        Signal s; s.amplitude=0; s.noise=4;
        spectrum(w,s);
        const SpectrumResult r=result();
        const SpectrumBand band=SpectrumBand::of(r,w);
        const float codes=band.noiseCodes(amplitude,w);
        const double want=std::sqrt(2*16./12*(band.last-band.first+1)/(Count/2));
        char message[96];
        std::snprintf(message,sizeof message,"%s: %.4f codes, expected %.4f",Names[unsigned(w)],codes,want);
        TEST_ASSERT_TRUE_MESSAGE(std::fabs(codes-want)<.03*want,message);
        TEST_ASSERT_EQUAL_FLOAT(1023,band.topHz); // 1 Hz bins: the band ends at its last bin but one.
    }
    // 10 Hz bins start the band at bin 2, which an offset's leak may fill.
    Signal s; s.amplitude=0; s.noise=4;
    spectrum(SpectrumWindow::Hann,s);
    const SpectrumBand band=SpectrumBand::of(result(Bins,10),SpectrumWindow::Hann);
    TEST_ASSERT_EQUAL_UINT(2,band.first);
    const float clean=band.noiseCodes(amplitude,SpectrumWindow::Hann);
    const float lobe[2]={amplitude[1],amplitude[2]};
    amplitude[2]=50;
    TEST_ASSERT_EQUAL_FLOAT(clean,band.noiseCodes(amplitude,SpectrumWindow::Hann,lobe));
    TEST_ASSERT_TRUE(band.noiseCodes(amplitude,SpectrumWindow::Hann)>clean*2);
    TEST_ASSERT_EQUAL_FLOAT(0,band.noiseCodes(nullptr,SpectrumWindow::Hann));
    TEST_ASSERT_EQUAL_FLOAT(0,SpectrumBand{}.noiseCodes(amplitude,SpectrumWindow::Hann));
}

void test_audio_band_uses_corrected_mains_bins_and_stops_at_the_last_center() {
    for (auto w : {SpectrumWindow::Hann, SpectrumWindow::Blackman}) {
        const auto band=SpectrumBand::of(result(Bins,49.2),w);
        TEST_ASSERT_EQUAL_UINT(1,band.first);
        TEST_ASSERT_EQUAL_UINT(406,band.last);
        TEST_ASSERT_FLOAT_WITHIN(.001,49.2,band.bottomHz);
        TEST_ASSERT_FLOAT_WITHIN(.01,19975.2,band.topHz);
        float input[Bins]={};
        input[0]=input[1]=input[2]=input[407]=100;
        input[406]=12;
        const float corrected[2]={3,4};
        const float reference=13/std::sqrt(SpectrumLevel::NoiseBandwidth[unsigned(w)]);
        TEST_ASSERT_FLOAT_WITHIN(.001,reference,band.noiseCodes(input,w,corrected));
        TEST_ASSERT_FALSE(SpectrumBand::of(result(Bins,20001),w).valid());
    }
}

void test_clipped_frame_hides_tone_and_noise() {
    Signal s;
    spectrum(SpectrumWindow::Hann,s);
    auto r=result(Bins,40);
    r.clipped=1;
    const auto t=SpectrumThd::estimate(r,amplitude,SpectrumWindow::Hann);
    TEST_ASSERT_FALSE(t.valid());
    TEST_ASSERT_FALSE(t.noiseValid());
    r.hasPeak=false;
    TEST_ASSERT_EQUAL_FLOAT(0,SpectrumThd::estimate(r,amplitude,SpectrumWindow::Hann).noiseCodes);
}

void test_sinad_is_the_inverse_of_thd_plus_noise() {
    SpectrumThd t;
    TEST_ASSERT_EQUAL_FLOAT(0,t.sinad());
    t.noisePercent=1;
    TEST_ASSERT_FLOAT_WITHIN(1e-4,40,t.sinad());
}

void test_no_spectrum_is_no_reading() {
    Signal s;
    spectrum(SpectrumWindow::Hann,s);
    SpectrumResult r=result();
    TEST_ASSERT_TRUE(SpectrumThd::estimate(r,amplitude,SpectrumWindow::Hann).valid());
    TEST_ASSERT_FALSE(SpectrumThd::estimate(r,nullptr,SpectrumWindow::Hann).valid());
    TEST_ASSERT_FALSE(SpectrumThd::estimate(r,amplitude,SpectrumWindow(7)).valid());
    r.hasPeak=false;
    TEST_ASSERT_FALSE(SpectrumThd::estimate(r,amplitude,SpectrumWindow::Hann).valid());
    r=result(); r.valid=false;
    TEST_ASSERT_FALSE(SpectrumThd::estimate(r,amplitude,SpectrumWindow::Hann).valid());
    TEST_ASSERT_FALSE(SpectrumThd{}.valid());
}
// The harmonics' markers are at multiples of the centre, so its error grows with the harmonic.
void test_the_harmonics_are_located_between_bins() {
    for (const auto w : {SpectrumWindow::Hann,SpectrumWindow::Hamming,SpectrumWindow::Blackman})
        for (const double bin : {100.,100.3,100.49,100.51,100.8}) {
            const auto t=thd(w,{bin,100,{{2,1,0},{3,1,0}}});
            TEST_ASSERT_TRUE(t.valid());
            for (unsigned h=1;h<=5;++h) TEST_ASSERT_DOUBLE_WITHIN(.02*h,h*bin,t.harmonicBin(result(),h));
        }
    TEST_ASSERT_EQUAL_UINT(4*sizeof(float),sizeof(SpectrumThd)); // The centre took no room: plot::Model keeps a reading.
}
// THD takes every harmonic it measured, THD+N and SINAD those up to the measured band's last bin.
void test_the_harmonics_a_readout_includes() {
    using D=SpectrumDistortion;
    const auto last=[](SpectrumWindow w,double bandBins,D readout,unsigned bins=Bins) {
        const auto r=result(bins,20000/bandBins);
        const auto t=SpectrumThd::estimate(r,amplitude,w);
        TEST_ASSERT_TRUE(t.valid());
        TEST_ASSERT_EQUAL(readout!=D::Thd && w==SpectrumWindow::Hamming,readout!=D::Thd && !t.noiseValid());
        return t.lastHarmonic(r,w,readout);
    };
    Signal s{100,100,{{2,3,0},{3,2,0},{4,2,0},{5,1,0}}}; s.noise=2;
    for (const auto w : {SpectrumWindow::Hann,SpectrumWindow::Blackman}) {
        spectrum(w,s);
        for (const auto readout : {D::ThdN,D::Sinad}) {
            TEST_ASSERT_EQUAL_UINT(5,last(w,900.5,readout));
            TEST_ASSERT_EQUAL_UINT(4,last(w,400.5,readout)); // On the band's last bin, and just past it.
            TEST_ASSERT_EQUAL_UINT(3,last(w,399.5,readout));
            TEST_ASSERT_EQUAL_UINT(2,last(w,200.5,readout));
            TEST_ASSERT_EQUAL_UINT(0,last(w,199.5,readout)); // A THD+N of noise alone.
        }
        TEST_ASSERT_EQUAL_UINT(5,last(w,199.5,D::Thd));
        TEST_ASSERT_EQUAL_UINT(3,last(w,900.5,D::Thd,400)); // The FFT ends before H4.
    }
    spectrum(SpectrumWindow::Hamming,s);
    TEST_ASSERT_EQUAL_UINT(5,last(SpectrumWindow::Hamming,900.5,D::Thd));
    TEST_ASSERT_EQUAL_UINT(0,last(SpectrumWindow::Hamming,900.5,D::ThdN));
    for (const auto readout : {D::Thd,D::ThdN,D::Sinad})
        TEST_ASSERT_EQUAL_UINT(0,SpectrumThd{}.lastHarmonic(result(),SpectrumWindow::Hann,readout));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_harmonics_are_located_between_bins);
    RUN_TEST(test_the_harmonics_a_readout_includes);
    RUN_TEST(test_a_pure_tone_reads_near_zero);
    RUN_TEST(test_a_known_harmonic_mix);
    RUN_TEST(test_single_harmonic_levels);
    RUN_TEST(test_rectangular_reads_only_a_fundamental_on_a_bin);
    RUN_TEST(test_adjacent_harmonics_at_the_closest_spacing);
    RUN_TEST(test_a_fundamental_close_to_dc_is_no_reading);
    RUN_TEST(test_the_band_limits_the_harmonics);
    RUN_TEST(test_the_floor_of_a_quantized_record);
    RUN_TEST(test_a_clipped_sine_is_no_reading);
    RUN_TEST(test_a_weak_fundamental_is_no_reading);
    RUN_TEST(test_a_harmonic_stronger_than_its_fundamental_is_no_reading);
    RUN_TEST(test_a_subharmonic_over_minus_40_dbc_is_no_reading);
    RUN_TEST(test_an_unresolved_pair_is_no_reading);
    RUN_TEST(test_a_spur_between_harmonics_is_left_out);
    RUN_TEST(test_no_spectrum_is_no_reading);
    RUN_TEST(test_thd_plus_noise_of_harmonics_alone);
    RUN_TEST(test_thd_plus_noise_of_known_noise);
    RUN_TEST(test_sinad_of_a_quantized_record);
    RUN_TEST(test_thd_plus_noise_windows);
    RUN_TEST(test_the_audio_band);
    RUN_TEST(test_the_noise_level);
    RUN_TEST(test_audio_band_uses_corrected_mains_bins_and_stops_at_the_last_center);
    RUN_TEST(test_clipped_frame_hides_tone_and_noise);
    RUN_TEST(test_sinad_is_the_inverse_of_thd_plus_noise);
    return UNITY_END();
}
