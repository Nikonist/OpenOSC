#include "openosc/acquisition/spectrum.hpp"
#include "openosc/acquisition/spectrum_thd.hpp"
#include "openosc/acquisition/spectrum_level.hpp"
#include "openosc/acquisition/spectrum_peak.hpp"
#include <algorithm>
#include <cmath>
#include <type_traits>
#include <new>
#include "arm_math.h"

namespace openosc::scope {
namespace {
constexpr double Pi=3.14159265358979323846;
constexpr unsigned CicOrder=SpectrumPeak::CicOrder; // Plain averaging leaves alias lobes at only -13 dB.
static_assert(CicOrder == 4); // The sample loop below unrolls the four integrator stages.
double fourthPower(double v) { const double squared=v*v; return squared*squared; }
// Three-bin complex interpolation fits an isolated rectangular-window tone.
// The imaginary residual and both neighbour magnitudes guard against blended lobes.
bool rectangularOffset(const SpectrumResult &r, const float *magnitudes, const float *bins, double &offset) {
    constexpr unsigned EdgeGuard=16;
    if (r.decimation != 1 || r.peakBin < EdgeGuard ||
        r.peakBin + EdgeGuard >= r.bins) return false;
    const unsigned k=r.peakBin;
    const double ar=bins[2*(k-1)],ai=bins[2*(k-1)+1],br=bins[2*k],bi=bins[2*k+1],
        cr=bins[2*(k+1)],ci=bins[2*(k+1)+1];
    const double nr=ar-cr,ni=ai-ci,dr=2*br-ar-cr,di=2*bi-ai-ci;
    const double power=dr*dr+di*di;
    if (!(power>0)) return false;
    const double d=(nr*dr+ni*di)/power, residual=(ni*dr-nr*di)/power;
    const double span=std::abs(d);
    const double centre=magnitudes[k],strong=std::max(magnitudes[k-1],magnitudes[k+1])/centre,
        weak=std::min(magnitudes[k-1],magnitudes[k+1])/centre;
    const bool passes=!(span>.505 || std::abs(residual)>.015 ||
        std::abs(strong-span/(1-span))>.025 || std::abs(weak-span/(1+span))>.015);
    if (!passes) {
        if (!(r.peakCodes<=4 && strong>=.65)) return false;
        const int direction=magnitudes[k+1]>magnitudes[k-1] ? 1 : -1;
        const unsigned p=unsigned(int(k)+direction);
        const double pr=bins[2*p],pi=bins[2*p+1],rr=br-pr,ri=bi-pi;
        const double norm=rr*rr+ri*ri;
        if (!(norm>0)) return false;
        const double f=-(pr*rr+pi*ri)/norm, imag=std::abs(pi*rr-pr*ri)/norm;
        if (!(f>=.385 && f<=.505 && imag<=.042)) return false;
        // Compare complex sidelobes on both sides to reject mixed peaks.
        double error=0, worst=0;
        for (int j=-6;j<=6+1;++j) {
            if (j==0 || j==1) continue;
            const unsigned b=unsigned(int(k)+j*direction);
            const double ratio=f*(1-f)/(f-j);
            const double er=bins[2*b]-ratio*rr,ei=bins[2*b+1]-ratio*ri;
            const double e=er*er+ei*ei;
            if (e>.030*.030*norm) return false;
            error+=e;
            worst=std::max(worst,e);
        }
        if (error>12*.017*.017*norm) return false;
        // Reject conspicuous energy outside the candidate's main lobe.
        double sideError=0;
        const int radius=std::min(24,std::min(int(k)-2,int(r.bins-k)-3));
        if (radius<8) return false;
        for (int j=-radius;j<=radius;++j) {
            if (j>=-6 && j<=7) continue;
            const unsigned b=unsigned(int(k)+j*direction);
            const double ratio=f*(1-f)/(f-j);
            const double er=bins[2*b]-ratio*rr,ei=bins[2*b+1]-ratio*ri;
            const double e=er*er+ei*ei;
            if (e>.027*.027*norm) return false;
            sideError+=e;
        }
        if (sideError>(2*radius-13)*.016*.016*norm) return false;
        const double rms=std::sqrt(error/(12*norm));
        const double risk=std::max(rms,std::sqrt(worst/norm)*.65);
        const double weight=std::clamp((.021-risk)/(.021-.009),0.,1.);
        const double a=std::log(std::max(magnitudes[k-1],1e-12f));
        const double b=std::log(std::max(magnitudes[k],1e-12f));
        const double c=std::log(std::max(magnitudes[k+1],1e-12f));
        const double div=a-2*b+c;
        const double fallback=std::abs(div)>1e-12 ? std::clamp(.5*(a-c)/div,-.5,.5) : 0.;
        const double shift=direction*std::min(f,.5)-fallback;
        const double jump=std::clamp((std::abs(shift)-.045)/(.095-.045),0.,1.);
        offset=fallback+jump*weight*shift;

        return true;
    }
    offset=std::clamp(d,-.5,.5);
    return true;
}
// The CIC correction visits contiguous bins. Generate sin(k * angle) using the
// recurrence in double precision; the amplitude array ultimately stores floats.
class BinSine {
public:
    explicit BinSine(double angle) : factor_(2*std::cos(angle)), current_(std::sin(angle)) {}
    double next() {
        const double value=current_;
        current_=factor_*current_-previous_;
        previous_=value;
        return value;
    }
private:
    double factor_, current_, previous_=0;
};
// FFT averages (GitHub #335): a running mean of powers with weight 1/n, so the noise floor keeps
// its level while its spread falls and steady tones stand out of it.
void joinMean(float *mean,const float *frame,unsigned count,unsigned n) {
    const float weight=1.f/float(n);
    for (unsigned k=0;k<count;++k) {
        const float power=mean[k]*mean[k];
        mean[k]=std::sqrt(power+(frame[k]*frame[k]-power)*weight);
    }
}
// An off-bin tone has a nonzero record mean. Subtracting it before windowing
// creates a false low-frequency component. For band power only, taper the outer
// eighths of the record with a smooth cubic ramp. The symmetric ramps together
// remove exactly one eighth of the weight. The flat middle preserves mains hum.
float bandOffset(const float *samples,unsigned count,float sum) {
    const unsigned edge=count/8;
    const float scale=1.f/edge;
    float ends=0;
    for (unsigned i=0;i<edge;++i) {
        const float t=(edge-i-.5f)*scale;
        ends+=(samples[i]+samples[count-1-i])*t*t*(3-2*t);
    }
    return (sum-ends)/(count-edge);
}
// Check both rails before CIC filtering smooths a clipped peak away.
inline bool atRail(int sample) { return unsigned(sample+127)>=254; }
template <typename Word>
__attribute__((noinline)) bool decimate(SpectrumStorage &s,const FrameView &frame,Channel channel,
                                       unsigned count,unsigned step,float &sum,bool &clipped) {
    // Unsigned integrator and comb wraps cancel in the final signed result.
    Word integrators[CicOrder]={},delays[CicOrder]={};
    const auto push=[&](int32_t sample) __attribute__((always_inline)) {
        clipped|=atRail(sample);
        integrators[0]+=Word(sample);
        integrators[1]+=integrators[0];
        integrators[2]+=integrators[1];
        integrators[3]+=integrators[2];
    };
    const auto pull=[&]() __attribute__((always_inline)) {
        Word value=integrators[CicOrder-1];
        for (unsigned n=0;n<CicOrder;++n) { const Word input=value; value-=delays[n]; delays[n]=input; }
        return std::make_signed_t<Word>(value);
    };
    int16_t initialCode;
    if (!frame.signedCode(channel,0,initialCode)) return false;
    // Settle on the first sample so the record starts without a filter transient.
    for (unsigned n=0;n<CicOrder;++n) {
        for (unsigned j=0;j<step;++j) push(initialCode);
        pull();
    }
    auto reader=frame.cursor(channel);
    const double gain=fourthPower(step);
    const uint32_t quadratic=step*(step+1)/2, cubic=quadratic*(step+2)/3;
    const auto pushBlock=[&]() __attribute__((always_inline)) {
        if constexpr (sizeof(Word)==sizeof(uint32_t)) return reader.run(step,push)==step;
        else {
            // Accumulate from zero for this block. The first three stages fit in signed
            // 32 bits: the largest magnitude is 128 * C(step+2, 3), with step <= 256.
            constexpr uint32_t maxStep=FrameMetadata::MaximumRing/SpectrumStorage::Capacity;
            static_assert(int64_t(128)*maxStep*(maxStep+1)*(maxStep+2)/6 <= INT32_MAX);
            int32_t first=0, second=0, third=0;
            int64_t fourth=0;
            if (reader.run(step,[&](int16_t sample) __attribute__((always_inline)) {
                    clipped|=atRail(sample);
                    first+=sample;
                    second+=first;
                    third+=second;
                    fourth+=third;
                })!=step) return false;
            // Advance the previous block's state with zero input, then add this block's
            // contribution. Update in descending order so each term sees the old state.
            integrators[3]+=Word(fourth)+step*integrators[2]+quadratic*integrators[1]+cubic*integrators[0];
            integrators[2]+=Word(third)+step*integrators[1]+quadratic*integrators[0];
            integrators[1]+=Word(second)+step*integrators[0];
            integrators[0]+=Word(first);
            return true;
        }
    };
    for (unsigned i=0;i<count;++i) {
        if (!pushBlock()) return false;
        s.real[i]=float(double(pull())/gain);
        sum+=s.real[i];
    }
    return true;
}
}
void Spectrum::window(SpectrumStorage &s,unsigned count,SpectrumWindow type) {
    if (s.windowCount==count && s.cachedWindow==type) return;
    s.windowCount=count; s.cachedWindow=type; s.weightSum=0;
    for (unsigned i=0;i<count;++i) {
        const double angle=2*Pi*i/(count-1);
        const float weight=type==SpectrumWindow::Rectangular ? 1 : type==SpectrumWindow::Hann ? .5-.5*std::cos(angle) :
            type==SpectrumWindow::Hamming ? .54-.46*std::cos(angle) : .42-.5*std::cos(angle)+.08*std::cos(2*angle);
        s.weights[i]=weight; s.weightSum+=weight;
    }
    for (unsigned k=0;k<3;++k) { // Rotating by e^(-2 pi i k/count) a sample.
        const double c=std::cos(2*Pi*k/count),d=-std::sin(2*Pi*k/count);
        double re=0,im=0,zr=1,zi=0;
        for (unsigned i=0;i<count;++i) {
            re+=s.weights[i]*zr; im+=s.weights[i]*zi;
            const double t=zr*c-zi*d; zi=zr*d+zi*c; zr=t;
        }
        s.windowBins[k][0]=float(re); s.windowBins[k][1]=float(im);
    }
}
// CMSIS-DSP real FFT (v1.14.4, the algorithm family the factory firmware links): the packed
// output keeps DC in [0], Nyquist in [1], then re/im pairs of bins 1..count/2-1.
bool Spectrum::transform(SpectrumStorage &s,unsigned count) {
    arm_rfft_fast_instance_f32 instance;
    if (arm_rfft_fast_init_f32(&instance,uint16_t(count))!=ARM_MATH_SUCCESS) return false;
    auto *packed = new (s.imaginary) float[SpectrumStorage::Capacity];
    arm_rfft_fast_f32(&instance,s.real,packed,0);
    return true;
}
bool Spectrum::calculate(SpectrumStorage &s,const FrameView &frame,const SpectrumOptions &options,bool continuing) {
    const SpectrumResult shown=s.result;
    s.result={};
    const auto &metadata=frame.metadata();
    if (!frame.valid() || !options.valid() || !metadata.channels[options.channel].enabled) return false;
    unsigned count=SpectrumStorage::Capacity;
    while (count>metadata.samples) count>>=1;
    if (count<SpectrumStorage::MinimumCount) return false;
    window(s,count,options.window);
    // Spanning the whole record gives the resolution its time window allows; the
    // CIC filter keeps content above the reduced Nyquist from folding back.
    const unsigned step=options.fullRate ? 1 : metadata.samples/count;
    uint32_t first=0;
    if (options.fullRate) {
        const uint32_t lastStart=metadata.samples-count;
        if (metadata.rolling) first=lastStart;
        else {
            const uint32_t center=metadata.triggered ? metadata.triggerIndex :
                metadata.pretriggerKnown ? metadata.pretrigger : metadata.samples/2;
            first=std::min(center-std::min<uint32_t>(center,count/2),lastStart);
        }
    }
    float sum=0;
    bool clipped=false;
    if (step==1) {
        auto reader=frame.cursor(Channel(options.channel),first);
        unsigned i=0;
        if (reader.run(count,[&](int16_t sample) __attribute__((always_inline)) {
                clipped|=atRail(sample);
                s.real[i++]=sample;
                sum+=sample;
            })!=count) return false;
    } else {
        const auto channel=Channel(options.channel);
        // Four cascaded boxcars have nonnegative weights summing to step^4. With codes in
        // [-128, 127], step <= 64 fits the final signed 32-bit result. Deeper records need 64 bits.
        constexpr unsigned MaxStep32=64;
        if (!(step<=MaxStep32 ? decimate<uint32_t>(s,frame,channel,count,step,sum,clipped)
                             : decimate<uint64_t>(s,frame,channel,count,step,sum,clipped))) return false;
    }
    const auto &channel=metadata.channels[options.channel];
    const double binHz=metadata.samplesPerSecond.value()/(count*step);
    const float baseline=options.window==SpectrumWindow::Rectangular ||
                         binHz<SpectrumBand::LowHz/2 || binHz>SpectrumBand::HighHz
        ? sum/count : bandOffset(s.real,count,sum);
    const float offset=options.removeDc ? sum/count : channel.calibrated ? channel.zeroCode : 0;
    for (unsigned i=0;i<count;++i) s.real[i]=(s.real[i]-offset)*s.weights[i];
    if (!transform(s,count)) return false;
    auto &r=s.result;
    // Near the reduced Nyquist the filter cannot separate aliases, so that band is not shown.
    r.first=first; r.count=count; r.decimation=step;
    r.bins=(step>1 ? count*3/8 : count/2)+1; r.binHz=binHz;
    // A frame joins the shown mean only over the same bins; the first one, or Off, replaces it.
    const bool joins=continuing && shown.valid && shown.count==count && shown.decimation==step && shown.bins==r.bins;
    r.averaged=std::min<unsigned>(joins ? shown.averaged+1 : 1,options.averages);
    r.clipped=clipped ? options.averages : joins && shown.clipped ? shown.clipped-1 : 0;
    // This frame's magnitudes: in place, or in the spent input while they join the mean.
    float *magnitude=r.averaged>1 ? s.real : s.amplitude;
    // Magnitudes of bins 1..: count/2-1 complex pairs at most, inside the packed output.
    const float *packed=s.imaginary;
    float lobe[2];
    SpectrumPeak::lobe(packed,s.windowBins,s.weightSum,lobe);
    // Remove the estimated offset independently of the display setting. A low AC tone (e.g. mains hum)
    // spreads power into bin 0. Count it once alongside bin 1 when that bin is in band.
    const float mean=baseline-offset, dc=packed[0]-mean*s.weightSum;
    float bandLobe[2];
    for (unsigned k=1;k<=2;++k) {
        const float re=packed[2*k]-mean*s.windowBins[k][0], im=packed[2*k+1]-mean*s.windowBins[k][1];
        bandLobe[k-1]=std::sqrt(re*re+im*im+(k==1 ? .5f*dc*dc : 0.f))*2/s.weightSum;
    }
    magnitude[0]=std::abs(packed[0]);
    const unsigned pairs=std::min(r.bins,count/2)-1;
    arm_cmplx_mag_f32(packed+2,magnitude+1,pairs);
    if (r.bins>count/2) magnitude[count/2]=std::abs(packed[1]);
    if (step>1) {
        BinSine signal(Pi/count), reduced(Pi/(count*step));
        // Response of the decimation filter, used to undo the attenuation in its passband.
        const float factor=2/s.weightSum;
        for (unsigned k=1;k<r.bins;++k) {
            const double response=fourthPower(signal.next()/(step*reduced.next()));
            magnitude[k]=(magnitude[k]*factor)/float(response);
        }
        magnitude[0]*=1/s.weightSum;
    } else {
        for (unsigned k=0;k<r.bins;++k)
            magnitude[k]*=(k==0 || k==count/2 ? 1 : 2)/s.weightSum;
    }
    // The FFT Pk readout (#224) works on the mean, its lobe included.
    if (r.averaged>1) {
        joinMean(s.amplitude,magnitude,r.bins,r.averaged);
        joinMean(s.lobe,lobe,2,r.averaged);
        joinMean(s.bandLobe,bandLobe,2,r.averaged);
    } else {
        std::copy(lobe,lobe+2,s.lobe);
        std::copy(bandLobe,bandLobe+2,s.bandLobe);
    }
    for (unsigned k=0;k<r.bins;++k) r.maximum=std::max(r.maximum,s.amplitude[k]);
    const unsigned lobeEnd=SpectrumPeak::First[unsigned(options.window)];
    r.peakBin=SpectrumPeak::find(s.amplitude,r.bins,unsigned(options.window),count,step,s.lobe,s.real); // real: the spent input.
    r.peakCodes=r.peakBin ? s.amplitude[r.peakBin] : 0;
    r.toneCodes=SpectrumLevel::toneCodes(s.amplitude,r.bins,r.peakBin,options.window,s.lobe);
    r.hasPeak=r.peakBin!=0;
    double bin=r.peakBin;
    if (r.hasPeak && r.peakBin+1<r.bins) {
        double d;
        // Keep one estimator throughout averaging, including the first frame after a restart.
        if (options.window==SpectrumWindow::Rectangular && options.averages==1 &&
            rectangularOffset(r,s.amplitude,packed,d))
            bin+=d;
        else {
            const double a=std::log(std::max(r.peakBin==lobeEnd ? s.lobe[lobeEnd-2] : s.amplitude[r.peakBin-1],1e-12f));
            const double b=std::log(std::max(s.amplitude[r.peakBin],1e-12f));
            const double c=std::log(std::max(s.amplitude[r.peakBin+1],1e-12f));
            const double divisor=a-2*b+c;
            if (std::abs(divisor)>1e-12) bin+=std::clamp(.5*(a-c)/divisor,-.5,.5);
        }
    }
    r.peakHz=bin*r.binHz; r.valid=true;
    return true;
}
} // namespace openosc::scope
