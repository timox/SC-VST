#pragma once
#include <array>
#include <algorithm>
#include <cmath>

namespace timox::scfx {
inline constexpr unsigned analyzerCount=8;
using Features=std::array<float,19>; // Indices match Source, including comparison signals.
using BusValues=std::array<Features,analyzerCount+1>;


// Power in 12 logarithmic bands, wideband RMS, peak and side/mid ratio.
// No waveform leaves the source track.
struct Spectrum {
    std::array<float,12> bands{};
    float rms=0, peak=0, width=0;
};
struct Difference {
    float level=0, crest=0, width=0, distance=0;
    std::array<float,12> shift{};
};
inline Difference difference(const Spectrum& before,const Spectrum& after) noexcept {
    Difference result;
    constexpr float floor=0.00001f;
    if(before.rms<floor && after.rms<floor) return result;
    auto db=[](float v){return 20.f*std::log10((std::max)(v,0.00001f));};
    result.level=db(after.rms)-db(before.rms);
    if(before.rms<floor || after.rms<floor) return result;
    result.crest=db(after.peak)-db(before.peak)-result.level;
    result.width=after.width-before.width;
    for(unsigned i=0;i<12;++i) {
        result.shift[i]=after.bands[i]-before.bands[i];
        result.distance+=std::abs(result.shift[i])*0.5f;
    }
    return result;
}
class SpectralMeter {
    struct Band {
        double coeff=0,damp=0,power=0;
        double low[2]{},band[2]{};
    };
    Band filters[12]{};
    double sr=0,power=0,side=0,peak=0;
    static constexpr double centers[]={50,90,150,250,400,630,1000,1600,2500,4000,6400,11000};
public:
    template<size_t N>
    Spectrum measure(const std::array<std::array<float,N>,2>& dry,double rate) noexcept {
        if(sr!=rate) {
            sr=rate;
            for(unsigned k=0;k<12;++k) {
                auto& f=filters[k];
                f.coeff=std::tan(3.141592653589793*(std::min)(centers[k]/rate,0.44));
                f.damp=1./(1.+f.coeff*(0.6+f.coeff));
            }
        }
        const double blend=1.-std::exp(-double(N)/(sr*0.05));
        double sq=0,stereo=0,maximum=0;
        std::array<std::array<double,N>,2> x{};
        for(unsigned j=0;j<N;++j) {
            for(unsigned c=0;c<2;++c) {
                const double v=std::isfinite(dry[c][j])?std::clamp(double(dry[c][j]),-32.,32.):0.;
                x[c][j]=v;
                maximum=(std::max)(maximum,std::abs(v));
                sq+=v*v;
            }
            const double delta=x[0][j]-x[1][j];
            stereo+=delta*delta*0.5;
        }
        power+=blend*(sq/(2*N)-power);
        side+=blend*(stereo/(2*N)-side);
        peak=(std::max)(maximum,peak*std::exp(-double(N)/(sr*0.15)));
        Spectrum result;
        result.rms=float(std::sqrt(power));
        result.peak=float(peak);
        result.width=float(std::sqrt(side/(power+1e-20)));
        double total=0;
        for(auto& f:filters) {
            double e=0;
            for(int c=0;c<2;++c) {
                for(double sample:x[c]) {
                    const double v=(f.band[c]+f.coeff*(sample-f.low[c]))*f.damp;
                    f.low[c]+=2*f.coeff*v;
                    f.band[c]=2*v-f.band[c];
                    e+=v*v;
                }
                if(std::abs(f.low[c])<1e-20) f.low[c]=0;
                if(std::abs(f.band[c])<1e-20) f.band[c]=0;
            }
            f.power+=blend*(e-f.power);
            total+=f.power;
        }
        for(unsigned k=0;k<12;++k) result.bands[k]=float(filters[k].power/(total+1e-20));
        return result;
    }
};
}
