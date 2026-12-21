#include "openosc/acquisition/spectrum_peak.hpp"
#include <algorithm>
#include <cmath>

namespace openosc::scope {
namespace {
constexpr double Pi=3.14159265358979323846;
// The decimation filter's response that Spectrum divided out of bins 1, 2, ... (sines by recurrence).
class Response {
public:
    Response(unsigned count,unsigned step):step_(step),signal_(Pi/count),reduced_(Pi/(double(count)*step)) {}
    __attribute__((always_inline)) float next() {
        const double s=signal_.next(),r=reduced_.next();
        if (step_<2) return 1;
        const double v=s/(step_*r),squared=v*v;
        return float(squared*squared);
    }
private:
    struct Sine {
        explicit Sine(double angle):factor(2*std::cos(angle)),current(std::sin(angle)) {}
        double next() { const double v=current; current=factor*current-previous; previous=v; return v; }
        double factor,current,previous=0;
    };
    unsigned step_;
    Sine signal_,reduced_;
};
// |W(k)| of a symmetric cosine-sum window of count points: its Dirichlet kernels share one phase.
double windowGain(unsigned window,unsigned count,double k) {
    static constexpr double C[4][3]={{1,0,0},{.5,.5,0},{.54,.46,0},{.42,.5,.08}};
    const double r=double(count)/(count-1);
    const auto kernel=[count](double f) { const double s=std::sin(Pi*f/count); return std::abs(s)<1e-12 ? double(count) : std::sin(Pi*f)/s; };
    const double *c=C[window];
    return std::abs(c[0]*kernel(k)+c[1]/2*(kernel(k-r)+kernel(k+r))+c[2]/2*(kernel(k-2*r)+kernel(k+2*r)));
}
}
void SpectrumPeak::lobe(const float *packed,const float (&window)[3][2],float weightSum,float (&out)[2]) {
    const float dc=packed[0]/window[0][0];
    for (unsigned k=1;k<3;++k)
        out[k-1]=std::hypot(packed[2*k]-dc*window[k][0],packed[2*k+1]-dc*window[k][1])*2/weightSum;
}
unsigned SpectrumPeak::find(const float *amplitude,unsigned bins,unsigned window,unsigned count,unsigned step,
                            const float (&lobe)[2],float *scratch) {
    static_assert(CicOrder==4,"Response raises to the fourth power");
    if (window>3 || !count) return 0;
    const unsigned first=First[window];
    if (bins<first+2) return 0;
    Response median(count,step);
    for (unsigned k=1;k<bins;++k) scratch[k-1]=amplitude[k]*median.next();
    const unsigned middle=(bins-1)/2;
    std::nth_element(scratch,scratch+middle,scratch+bins-1);
    const float beyond=*std::max_element(lobe,lobe+(first-1));
    const float noise=std::max(scratch[middle]*Margin,1e-5f),skirt=beyond*Sidelobe[window];
    Response response(count,step);
    for (unsigned k=1;k<first;++k) response.next();
    const double offset=2*amplitude[0]/windowGain(window,count,0); // The offset's leak a unit of |W(k)|.
    unsigned peak=0;
    // Not the last bin: decimation's correction lifts the band edge; at full rate a tone and its image meet there.
    for (unsigned k=first;k+1<bins;++k) {
        const float a=amplitude[k],left=k==first ? lobe[k-2] : amplitude[k-1],raw=a*response.next();
        if (a>skirt*std::min(1.f,Reach[window]/float(k)) && a>left && a>=amplitude[k+1] &&
            (!peak || a>amplitude[peak]) && raw>noise && raw>2*offset*windowGain(window,count,k)) peak=k;
    }
    return peak && amplitude[peak]>beyond ? peak : 0;
}
} // namespace openosc::scope
