#pragma once
#include "ids.h"
#include "../dsp/Preset.h"
#include "../session/Runtime.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include <atomic>
#ifdef SCFX_DIRECT
#include "../direct/Engine.h"
#endif
namespace timox::scfx {
class Processor final : public Steinberg::Vst::AudioEffect {
    Runtime runtime;
    Preset preset;
    std::atomic<float> wet{1.f};
    bool active=false, requested=false;
#ifndef SCFX_DIRECT
    Steinberg::uint32 chainMode=0;
    std::string selection="-\n-";
    // Measured round trip of the TimoxVasio insert, announced to the host for delay compensation.
    std::atomic<Steinberg::uint32> latency{0};
#endif
#ifdef SCFX_DIRECT
    bool routing=false;
#else
    bool routing=true;
#endif
    void restore();
public:
#ifdef SCFX_DIRECT
    Steinberg::uint32 PLUGIN_API getLatencySamples() override { return Engine::latency; }
#else
    Steinberg::uint32 PLUGIN_API getLatencySamples() override { return latency.load(); }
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
};
}
