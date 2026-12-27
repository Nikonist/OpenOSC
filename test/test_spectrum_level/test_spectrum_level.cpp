// Absolute FFT levels (include/openosc/acquisition/spectrum_level.hpp): the dBV and dBu offsets from
// dBFS, the fallback to dBFS without calibration, and a tone's level from one-sided spectra of 2048
// samples scaled as Spectrum scales them (2 / sum(weights): a sine of amplitude A codes reads A on its bin).
#include "openosc/acquisition/spectrum_level.hpp"
#include <cmath>
#include <cstdio>
#include <unity.h>

using openosc::scope::SpectrumLevel;
using openosc::scope::SpectrumScale;
using openosc::scope::SpectrumWindow;

namespace {
constexpr unsigned Count=2048, Bins=Count/2+1;
constexpr double Pi=3.14159265358979323846;
const SpectrumWindow Windows[]={SpectrumWindow::Rectangular,SpectrumWindow::Hann,SpectrumWindow::Hamming,SpectrumWindow::Blackman};
const char *const Names[]={"Rectangular","Hann","Hamming","Blackman"};
float amplitude[Bins];

double weight(SpectrumWindow w,unsigned i) {
    const double a=2*Pi*i/(Count-1); // Symmetric, as Spectrum::window.
    switch (w) {
    case SpectrumWindow::Rectangular: return 1;
    case SpectrumWindow::Hann: return .5-.5*std::cos(a);
    case SpectrumWindow::Hamming: return .54-.46*std::cos(a);
    default: return .42-.5*std::cos(a)+.08*std::cos(2*a);
    }
}
// A sine of `codes` peak at `bin`, windowed; its magnitudes up to Nyquist around the tone.
void tone(SpectrumWindow w,double bin,double codes) {
    static double x[Count];
    double sum=0;
    for (unsigned i=0;i<Count;++i) {
        x[i]=codes*std::sin(2*Pi*bin*i/Count+.7)*weight(w,i);
        sum+=weight(w,i);
    }
    for (unsigned k=0;k<Bins;++k) {
        amplitude[k]=0;
        if (k+8<bin || k>bin+8) continue; // The bins toneCodes reads, and more.
        double re=0,im=0;
        for (unsigned i=0;i<Count;++i) {
            const double a=2*Pi*double(k)*i/Count;
            re+=x[i]*std::cos(a); im-=x[i]*std::sin(a);
        }
        amplitude[k]=float(std::sqrt(re*re+im*im)*2/sum);
    }
}
unsigned peak() {
    unsigned best=1;
    for (unsigned k=2;k<Bins;++k) if (amplitude[k]>amplitude[best]) best=k;
    return best;
}
double db(double ratio) { return 20*std::log10(ratio); }
} // namespace

void setUp() {}
void tearDown() {}

// 1 V RMS at the tip is 0 dBV and +2.218 dBu; dBFS and Linear have no offset.
void test_offsets() {
    const double oneVoltRms=std::sqrt(2.0)/SpectrumLevel::FullScaleCodes; // volts per code: 128 codes peak = 1 V RMS.
    TEST_ASSERT_DOUBLE_WITHIN(1e-9,0,SpectrumLevel::offset(SpectrumScale::Dbv,oneVoltRms));
    TEST_ASSERT_DOUBLE_WITHIN(1e-3,2.2185,SpectrumLevel::offset(SpectrumScale::Dbu,oneVoltRms));
    TEST_ASSERT_DOUBLE_WITHIN(1e-9,20,SpectrumLevel::offset(SpectrumScale::Dbv,10*oneVoltRms));
    TEST_ASSERT_DOUBLE_WITHIN(1e-9,0,SpectrumLevel::offset(SpectrumScale::Dbfs,oneVoltRms));
    TEST_ASSERT_DOUBLE_WITHIN(1e-9,0,SpectrumLevel::offset(SpectrumScale::Linear,oneVoltRms));
}
// Without calibration (volts per code 0) dBV and dBu show as dBFS, with no offset.
void test_uncalibrated_falls_back_to_dbfs() {
    TEST_ASSERT_TRUE(SpectrumLevel::shown(SpectrumScale::Dbv,0)==SpectrumScale::Dbfs);
    TEST_ASSERT_TRUE(SpectrumLevel::shown(SpectrumScale::Dbu,-1)==SpectrumScale::Dbfs);
    TEST_ASSERT_TRUE(SpectrumLevel::shown(SpectrumScale::Dbv,.01)==SpectrumScale::Dbv);
    TEST_ASSERT_TRUE(SpectrumLevel::shown(SpectrumScale::Linear,0)==SpectrumScale::Linear);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9,0,SpectrumLevel::offset(SpectrumScale::Dbu,0));
    TEST_ASSERT_EQUAL_STRING("dBFS",SpectrumLevel::unit(SpectrumLevel::shown(SpectrumScale::Dbv,0)));
    TEST_ASSERT_EQUAL_STRING("dBV",SpectrumLevel::unit(SpectrumScale::Dbv));
    TEST_ASSERT_EQUAL_STRING("dBu",SpectrumLevel::unit(SpectrumScale::Dbu));
}
// dBV and dBu name volts: a current probe's channel (GitHub #324) falls back as an uncalibrated one does.
void test_current_probe_falls_back_to_dbfs() {
    openosc::scope::ChannelMetadata input;
    input.calibrated=true; input.voltsPerCode=.01; input.probeNumerator=10;
    TEST_ASSERT_TRUE(SpectrumLevel::shown(SpectrumScale::Dbv,input)==SpectrumScale::Dbv);
    TEST_ASSERT_EQUAL_STRING("Vpk",SpectrumLevel::peakUnit(input.probeKind));
    input.probeKind=openosc::scope::ProbeKind::Current;
    TEST_ASSERT_TRUE(SpectrumLevel::shown(SpectrumScale::Dbv,input)==SpectrumScale::Dbfs);
    TEST_ASSERT_TRUE(SpectrumLevel::shown(SpectrumScale::Dbu,input)==SpectrumScale::Dbfs);
    TEST_ASSERT_TRUE(SpectrumLevel::shown(SpectrumScale::Linear,input)==SpectrumScale::Linear);
    TEST_ASSERT_EQUAL_STRING("Apk",SpectrumLevel::peakUnit(input.probeKind));
    input.probeKind=openosc::scope::ProbeKind::Voltage; input.calibrated=false;
    TEST_ASSERT_TRUE(SpectrumLevel::shown(SpectrumScale::Dbu,input)==SpectrumScale::Dbfs);
}
// A tone reads its amplitude on a bin, a quarter and half a bin off it: within 0.05 dB for the
// tapered windows and 0.35 dB for Rectangular, where a single bin loses up to 1.4 dB (Hann) and 3.9 dB.
void test_tone_level_without_scalloping_loss() {
    for (unsigned w=0;w<4;++w) {
        const double tolerance=Windows[w]==SpectrumWindow::Rectangular ? .35 : .05;
        for (double offset : {0.,.25,.5}) {
            tone(Windows[w],200+offset,64);
            const unsigned bin=peak();
            const double level=db(SpectrumLevel::toneCodes(amplitude,Bins,bin,Windows[w])/64);
            char message[64];
            std::snprintf(message,sizeof message,"%s, %.2f bin off",Names[w],offset);
            TEST_ASSERT_DOUBLE_WITHIN_MESSAGE(tolerance,0,level,message);
        }
    }
    // The single bin the plot shows half a bin off: the loss this readout corrects.
    tone(SpectrumWindow::Hann,200.5,64);
    TEST_ASSERT_DOUBLE_WITHIN(.05,-1.42,db(amplitude[peak()]/64));
}
// A full-scale tone reads 0 dBFS; 1 V RMS at the tip reads 0 dBV.
void test_full_scale_tone() {
    tone(SpectrumWindow::Hann,300.3,SpectrumLevel::FullScaleCodes);
    const double codes=SpectrumLevel::toneCodes(amplitude,Bins,peak(),SpectrumWindow::Hann);
    TEST_ASSERT_DOUBLE_WITHIN(.05,0,SpectrumLevel::dbfs(codes));
    const double oneVoltRms=std::sqrt(2.0)/SpectrumLevel::FullScaleCodes;
    TEST_ASSERT_DOUBLE_WITHIN(.05,0,SpectrumLevel::dbfs(codes)+SpectrumLevel::offset(SpectrumScale::Dbv,oneVoltRms));
}
// No peak, no magnitudes or a peak past the band read 0; a peak near DC leaves bin 0 out.
void test_edges() {
    TEST_ASSERT_EQUAL_FLOAT(0,SpectrumLevel::toneCodes(amplitude,Bins,0,SpectrumWindow::Hann));
    TEST_ASSERT_EQUAL_FLOAT(0,SpectrumLevel::toneCodes(nullptr,Bins,10,SpectrumWindow::Hann));
    TEST_ASSERT_EQUAL_FLOAT(0,SpectrumLevel::toneCodes(amplitude,Bins,Bins,SpectrumWindow::Hann));
    float dc[8]={1000,3,4,0,0,0,0,0};
    TEST_ASSERT_DOUBLE_WITHIN(1e-4,std::sqrt(25/1.5),SpectrumLevel::toneCodes(dc,8,1,SpectrumWindow::Hann));
}
void test_dc_leakage_is_excluded_from_the_tone_level() {
    // A Hann-windowed tone at bin 2, with a large DC contribution to the first bin.
    const float raw[]={80,75,10,5,0};
    const float corrected[]={5,10};
    TEST_ASSERT_FLOAT_WITHIN(.001,10,SpectrumLevel::toneCodes(raw,5,2,SpectrumWindow::Hann,corrected));
}
void test_log_units_share_the_plot_and_probe_factor() {
    using namespace openosc::scope;
    ChannelMetadata input;
    input.voltsPerCode=.02;
    input.probeNumerator=10;
    TEST_ASSERT_EQUAL_DOUBLE(0,SpectrumLevel::tipVoltsPerCode(input));
    input.calibrated=true;
    TEST_ASSERT_DOUBLE_WITHIN(1e-9,.2,SpectrumLevel::tipVoltsPerCode(input));
    input.probeDenominator=0;
    TEST_ASSERT_EQUAL_DOUBLE(0,SpectrumLevel::tipVoltsPerCode(input));
    SpectrumOptions dbfs,other;
    for (auto scale : {SpectrumScale::Dbv,SpectrumScale::Dbu}) {
        other.scale=scale;
        TEST_ASSERT_TRUE(dbfs.same(other));
    }
    other.scale=SpectrumScale::Linear;
    TEST_ASSERT_FALSE(dbfs.same(other));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_offsets);
    RUN_TEST(test_uncalibrated_falls_back_to_dbfs);
    RUN_TEST(test_current_probe_falls_back_to_dbfs);
    RUN_TEST(test_tone_level_without_scalloping_loss);
    RUN_TEST(test_full_scale_tone);
    RUN_TEST(test_edges);
    RUN_TEST(test_dc_leakage_is_excluded_from_the_tone_level);
    RUN_TEST(test_log_units_share_the_plot_and_probe_factor);
    return UNITY_END();
}
