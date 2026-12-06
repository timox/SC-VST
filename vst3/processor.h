#pragma once
#include "edition.h"
#include "ids.h"
#include "../dsp/Preset.h"
#include "../session/Runtime.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include <atomic>
#if SCFX_EMBEDDED_SC
#include "../direct/Engine.h"
#endif
#if SCFX_ROUTING
#include "../session/Bridge.h"
#include <vector>
#endif
namespace timox::scfx {
class Processor final : public Steinberg::Vst::AudioEffect {
    Runtime runtime;
    Preset preset;
    std::atomic<float> wet{1.f};
    bool active=false, requested=false, testing=false;
    static constexpr const char* kTestSignal="{ |input| SinOsc.ar(440, 0, 0.1) ! 2 }";
#if SCFX_ROUTING
    // TimoxVasio client of the track: IN feeds the SuperCollider function, OUT receives its result.
    Bridge bridge;
    Steinberg::uint32 chainMode=0;
    int bridgeMode=-1;   // mode the running bridge was started in, -1 when stopped
    std::string selection="-\n-";
    std::vector<float> source[2], result[2];
#endif
#if SCFX_EMBEDDED_SC
    bool routing=false;
#endif
    void restore();
public:
#if SCFX_EMBEDDED_SC
    Steinberg::uint32 PLUGIN_API getLatencySamples() override { return Engine::latency; }
#endif
    Processor() {setControllerClass(ControllerUid);}
    static Steinberg::FUnknown* create(void*) {return static_cast<Steinberg::Vst::IAudioProcessor*>(new Processor);}
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown*) override;
    Steinberg::tresult PLUGIN_API setBusArrangements(Steinberg::Vst::SpeakerArrangement*,Steinberg::int32,Steinberg::Vst::SpeakerArrangement*,Steinberg::int32) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool) override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream*) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream*) override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData&) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage*) override;
#if SCFX_ROUTING
    Steinberg::tresult PLUGIN_API setupProcessing(Steinberg::Vst::ProcessSetup&) override;
#endif
};
}
