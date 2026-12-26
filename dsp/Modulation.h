#pragma once
#include "Macros.h"
#include "SoundChange.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace timox::scfx {
// Indices match the VST parameter IDs, including Dry/Wet at zero.
constexpr unsigned targetCount=kMacroCount+1;
enum Source : uint8_t { Off, Envelope, Bass, Middle, Treble, Transient, Pitch,
    Brightness, Sine, Sequence, RandomStep, ColorChange, Louder, Quieter, Wider, Narrower, Punchier, Flatter, SpectralRise, SourceCount };
inline void mapChange(Features& peaks,const Difference& change,float gain) noexcept {
    peaks[ColorChange]=change.distance;
    peaks[Louder]=change.level/18.f;peaks[Quieter]=-change.level/18.f;
    peaks[Wider]=change.width;peaks[Narrower]=-change.width;
    peaks[Punchier]=change.crest/12.f;peaks[Flatter]=-change.crest/12.f;
    for(unsigned i=8;i<12;++i) peaks[SpectralRise]+=change.shift[i];
    // Scale modulation only. Keep the chart and numerical readouts calibrated.
    for(unsigned s=ColorChange;s<SourceCount;++s) peaks[s]*=gain;
}
struct Route {
    uint8_t source=Off, depth=150, attack=5, release=20, rate=2;
    bool valid() const {
        return source<SourceCount && depth<=200 && attack<=100 && release<=200 && rate<=4;
    }
};
struct Modulation {
    std::array<Route,targetCount> routes{};
    std::array<uint8_t,16> steps{4,0,2,0,3,1,0,2,4,0,1,3,0,2,1,0};
    uint8_t bpm=140;
    std::array<uint8_t,targetCount> bus{};
    bool valid() const {
        return bpm>=40 && bpm<=240 &&
            std::all_of(bus.begin(),bus.end(),[](auto n){return n<=analyzerCount;}) &&
            std::all_of(routes.begin(),routes.end(),[](auto r){return r.valid();}) &&
            std::all_of(steps.begin(),steps.end(),[](auto v){return v<=4;});
    }
};
constexpr size_t legacyModBytes=5*targetCount+17;
static_assert(sizeof(Modulation)==legacyModBytes+targetCount);
static_assert(Brightness==7 && Envelope==1 && ColorChange==11 && SourceCount==19);
using ModValues=std::array<float,targetCount>;

// One control-thread writer. Skip a concurrent update until the next block.
// No UI lock, heap allocation or retry loop in the audio callback.
class ModExchange {
    static_assert(std::atomic<uint8_t>::is_always_lock_free && std::atomic<float>::is_always_lock_free);
    std::atomic<unsigned> version{0};
    std::array<std::atomic<uint8_t>,sizeof(Modulation)> bytes{};
    std::array<std::atomic<float>,targetCount> meters{};
public:
    ModExchange() {
        for(auto& m:meters) m.store(0);
        publish({});
    }
    void publish(const Modulation& settings) noexcept {
        ++version;
        const auto* src=reinterpret_cast<const unsigned char*>(&settings);
        for(size_t i=0;i<bytes.size();++i) bytes[i].store(src[i]);
        ++version;
    }
    void read(unsigned& last,Modulation& settings) const noexcept {
        auto current=version.load();
        if(current==last || (current&1)) return;
        Modulation next;
        auto* dst=reinterpret_cast<unsigned char*>(&next);
        for(size_t i=0;i<bytes.size();++i) dst[i]=bytes[i].load();
        if(version.load()==current) {settings=next;last=current;}
    }
    void display(const ModValues& values) noexcept {
        for(size_t i=0;i<meters.size();++i) meters[i].store(values[i],std::memory_order_relaxed);
    }
    ModValues levels() const noexcept {
        ModValues result{};
        for(size_t i=0;i<meters.size();++i) result[i]=meters[i].load(std::memory_order_relaxed);
        return result;
    }
};

class FeatureDetector {
    float low[2]{}, mid[2]{}, slow=0, pitchHz=0;
    int period=0;
    bool negative=false;
public:
    template<size_t N>
    Features measure(const std::array<std::array<float,N>,2>& dry,double sr) noexcept {
        Features values{};
        const float seconds=static_cast<float>(N/sr);
        const float a=1-std::exp(-6.2831853f*180/float(sr));
        const float b=1-std::exp(-6.2831853f*3200/float(sr));
        for(size_t j=0;j<N;++j) {
            for(unsigned c=0;c<2;++c) {
                const float x=std::isfinite(dry[c][j])?std::clamp(dry[c][j],-8.f,8.f):0.f;
                low[c]+=a*(x-low[c]); mid[c]+=b*(x-mid[c]);
                values[Envelope]=(std::max)(values[Envelope],std::abs(x));
                values[Bass]=(std::max)(values[Bass],std::abs(low[c]));
                values[Middle]=(std::max)(values[Middle],std::abs(mid[c]-low[c]));
                values[Treble]=(std::max)(values[Treble],std::abs(x-mid[c]));
            }
            // Schmitt crossings on a low-passed mono signal. Monophonic estimate.
            const float mono=(mid[0]+mid[1])*0.5f;
            if(++period>sr/35) {period=0;pitchHz=0;negative=false;}
            if(mono<-.003f) negative=true;
            if(negative && mono>.003f) {
                if(period>=sr/1800) pitchHz=float(sr/period);
                negative=false;period=0;
            }
        }
        values[Transient]=(std::max)(0.f,values[Envelope]-slow)*8;
        slow+=(values[Envelope]-slow)*(1-std::exp(-seconds/0.04f));
        values[Pitch]=pitchHz>0?std::log2(pitchHz/40.f)/5.f:0.f;
        values[Brightness]=values[Treble]/(values[Envelope]+0.005f);
        for(unsigned s=Envelope;s<=Treble;++s) values[s]*=4;
        for(auto& v:values) v=std::clamp(v,0.f,1.f);
        return values;
    }
};

class Modulator {
    FeatureDetector detector;
    std::array<uint8_t,targetCount> lastBus{};
    double phase=0;
    ModValues smooth{};
    std::array<uint8_t,targetCount> previous{};
    static float randomValue(unsigned index) noexcept {
        uint32_t x=(index+1)*2654435761u;
        x^=x>>16; x*=2246822519u; x^=x>>13;
        return float(x&65535)/65535.f;
    }
public:
    // The dry stereo input has already been buffered for the SC block.
    template<size_t N>
    ModValues process(const Modulation& mod,const std::array<std::array<float,N>,2>& dry,
                      double sr,const float* clock,ModValues base,const BusValues* external=nullptr) noexcept {
        bool audio=false, active=false;
        for(unsigned i=0;i<targetCount;++i) {
            auto r=mod.routes[i];
            active|=r.source!=Off;
            audio|=!mod.bus[i] && r.source!=Off && r.source<Sine;
        }
        if(!active) {previous.fill(Off);return base;}
        const float seconds=static_cast<float>(N/sr);
        const double bpm=clock[0]>0?clock[0]:mod.bpm;
        if(clock[2]>0) phase=clock[1];
        const double cycle=phase;
        phase+=seconds*bpm/240.;
        phase-=std::floor(phase);
        float values[SourceCount]{};
        if(audio) {
            const auto local=detector.measure(dry,sr);
            std::copy(local.begin(),local.end(),values);
        }
        for(unsigned i=0;i<targetCount;++i) {
            const auto r=mod.routes[i];
            if(previous[i]!=r.source || lastBus[i]!=mod.bus[i]) {
                smooth[i]=0;previous[i]=r.source;lastBus[i]=mod.bus[i];
            }
            if(!r.source) continue;
            const double p=cycle*(1u<<r.rate);
            float v=values[r.source];
            if(mod.bus[i] && (r.source<Sine || r.source>=ColorChange))
                v=external ? (*external)[mod.bus[i]][r.source] : 0.f;
            if(r.source==Sine) v=float(0.5-0.5*std::cos(p*6.28318530718));
            if(r.source==Sequence) v=mod.steps[unsigned(p*16)&15]*0.25f;
            if(r.source==RandomStep) v=randomValue(unsigned(p*16)% (16u<<r.rate));
            v=std::clamp(v,0.f,1.f);
            const float ms=v>smooth[i]?r.attack:5.f*r.release;
            smooth[i]+=(v-smooth[i])*(ms?1-std::exp(-seconds*1000/ms):1);
            base[i]=std::clamp(base[i]+(int(r.depth)-100)*0.01f*smooth[i],0.f,1.f);
        }
        return base;
    }
};
}
