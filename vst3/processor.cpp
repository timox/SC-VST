#include "processor.h"
#include "state.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#ifdef _WIN32
#include "../session/Log.h"
#else
static void logEvent(const char*,const std::string&,const std::string&) {}
#endif
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include <algorithm>
#include <cmath>

using namespace Steinberg;
using namespace Steinberg::Vst;
namespace timox::scfx {
tresult PLUGIN_API Processor::initialize(FUnknown* host) {
    auto result=AudioEffect::initialize(host);
    if (result==kResultOk) {
        processContextRequirements.needTempo().needProjectTimeMusic();
        addAudioInput(STR16("Input"),SpeakerArr::kStereo);
        addAudioOutput(STR16("Output"),SpeakerArr::kStereo);
    }
    return result;
}
tresult PLUGIN_API Processor::setBusArrangements(SpeakerArrangement* in,int32 ni,SpeakerArrangement* out,int32 no) {
    return ni==1 && no==1 && in[0]==SpeakerArr::kStereo && out[0]==in[0] ? kResultTrue : kResultFalse;
}
#if SCFX_ROUTING
tresult PLUGIN_API Processor::setupProcessing(ProcessSetup& setup) {
    const auto frames=static_cast<size_t>((std::max)(setup.maxSamplesPerBlock,int32{1}));
    for (auto* buffers:{source,result}) for (int c=0;c<2;++c) buffers[c].assign(frames,0.f);
    return AudioEffect::setupProcessing(setup);
}
#endif
void Processor::restore() {
#if SCFX_ROUTING
    // The track is a TimoxVasio client while the plug-in is active, whether or not SC runs. Restarting
    // the relay takes seconds, so it only restarts when the mode changes.
    if (active && bridgeMode!=static_cast<int>(chainMode)) {
        if (chainMode) bridge.startChain(processSetup.sampleRate);
        else bridge.startRouting(processSetup.sampleRate);
        bridgeMode=static_cast<int>(chainMode);
    }
#endif
    Preset local;
    if (active && testing) {runtime.start(processSetup.sampleRate,kTestSignal); return;}
#ifdef __linux__
    if (active && (requested || preset.automatic)) runtime.start(processSetup.sampleRate,preset.code);
#else
    if (active && (requested || (preset.automatic && loadLocal(presetPath(preset.name),local) && local.code==preset.code)))
        runtime.start(processSetup.sampleRate,preset.code);
#endif
}
tresult PLUGIN_API Processor::setActive(TBool value) {
    if (active!=bool(value)) {
        active=value;
        logEvent("vst",{},std::string(active?"activation":"desactivation")+" par l'hote, "+std::to_string(static_cast<int>(processSetup.sampleRate))+" Hz");
        // SC keeps running while the host suspends the plug-in: a reactivation at the same rate finds
        // the effect in place instead of compiling it again for seconds.
        if (active) {
            if (!runtime.matches(processSetup.sampleRate)) runtime.stop();
            restore();
        }
#if SCFX_ROUTING
        if (!active) {bridge.stop(); bridgeMode=-1;}
#endif
    }
    return AudioEffect::setActive(value);
}
tresult PLUGIN_API Processor::setState(IBStream* stream) {
    Preset restored;
    if (!readState(stream,restored)) return kResultFalse;
    // The same code keeps playing: hosts also call setState when nothing changed for SC.
    const bool sameCode=restored.code==preset.code;
    if (!sameCode) {runtime.stop(); requested=false; testing=false;}
#if SCFX_ROUTING
    bool saved=false;
    readRouting(stream,saved,selection);
    chainMode=0;
    if (saved) { IBStreamer reader(stream,kLittleEndian); uint32 mode=0;
        if (reader.readInt32u(mode) && mode<=2) chainMode=mode?1:0; }
    bridge.selectRoutes(selection);
#endif
    preset=std::move(restored);
    runtime.setModulation(preset.modulation);
#if SCFX_EMBEDDED_SC
    for (unsigned i=0;i<preset.macros.size();++i) runtime.setMacro(i,preset.macros[i]);
#endif
    wet.store(preset.wet);
    runtime.setMix(preset.wet);
    restore();
    return kResultOk;
}
tresult PLUGIN_API Processor::getState(IBStream* stream) {
    if (!stream) return kResultFalse;
    preset.wet=wet.load();
#if SCFX_EMBEDDED_SC
    for (unsigned i=0;i<preset.macros.size();++i) preset.macros[i]=runtime.macro(i);
#endif
    auto data=preset.encode();
    IBStreamer writer(stream,kLittleEndian);
    if (!writer.writeInt32u(static_cast<uint32>(data.size())) || writer.writeRaw(data.data(),data.size())!=data.size()) return kResultFalse;
#if SCFX_ROUTING
    if (!writer.writeInt32u(static_cast<uint32>(selection.size())) ||
        writer.writeRaw(selection.data(),selection.size())!=selection.size() || !writer.writeInt32u(chainMode)) return kResultFalse;
#endif
    return kResultOk;
}
tresult PLUGIN_API Processor::process(ProcessData& data) {
    if (auto* changes=data.inputParameterChanges) {
        for (int32 i=0;i<changes->getParameterCount();++i) {
            auto* q=changes->getParameterData(i);
            int32 offset; ParamValue value;
            if (q && q->getPointCount() &&
                q->getPoint(q->getPointCount()-1,offset,value)==kResultOk && std::isfinite(value)) {
                const auto normalized=static_cast<float>(std::clamp(value,0.,1.));
                const auto id=q->getParameterId();
                if (id==kWet) {wet.store(normalized); runtime.setMix(normalized);}
#if SCFX_EMBEDDED_SC
                else if (id>=1 && id<=preset.macros.size()) runtime.setMacro(id-1,normalized);
#endif
            }
        }
    }
    if (data.numInputs && data.numOutputs && data.numSamples>0 && data.inputs[0].numChannels==2 && data.outputs[0].numChannels==2) {
        Transport transport;
        if (const auto* ctx=data.processContext) {
            if (ctx->state & ProcessContext::kTempoValid) transport.bpm=ctx->tempo;
            if ((ctx->state & ProcessContext::kProjectTimeMusicValid) && (ctx->state & ProcessContext::kPlaying)) {
                transport.beats=ctx->projectTimeMusic;
                transport.positioned=true;
            }
        }
#if SCFX_ROUTING
        // IN: the track or a TimoxVasio port feeds the SC function. OUT: its result goes to the track,
        // or to a TimoxVasio port and the track stays silent (a Renoise track used only for routing).
        const int n=data.numSamples;
        float* const* track=data.inputs[0].channelBuffers32;
        float* const* out=data.outputs[0].channelBuffers32;
        if (static_cast<size_t>(n)<=source[0].size()) {
            float* src[2]={source[0].data(),source[1].data()};
            float* dst[2]={result[0].data(),result[1].data()};
            bridge.begin(n);
            const bool externalIn=bridge.inputExternal(), externalOut=bridge.outputExternal();
            if (externalIn) bridge.receive(src,n);
            runtime.process(externalIn?src:track,externalOut?dst:out,n,transport);
            if (externalOut) {
                bridge.send(dst,n);
                for (int c=0;c<2;++c) if (out[c]) std::fill(out[c],out[c]+n,0.f);
            }
            bridge.end();
        } else runtime.process(track,out,n,transport);
#else
        runtime.process(data.inputs[0].channelBuffers32,data.outputs[0].channelBuffers32,data.numSamples,transport);
#endif
        data.outputs[0].silenceFlags=0;
    }
    return kResultOk;
}
tresult PLUGIN_API Processor::notify(IMessage* msg) {
    if (!msg || !msg->getMessageID()) return kInvalidArgument;
    std::string_view action=msg->getMessageID();
    if (action=="mod-levels") {
        auto reply=owned(allocateMessage());
        if (!reply) return kResultFalse;
        const auto values=runtime.levels();
        reply->setMessageID("mod-levels");
        reply->getAttributes()->setBinary("values",values.data(),sizeof values);
        return sendMessage(reply);
    }
    if (action=="status") {
#if SCFX_ROUTING
        bridge.takeLatency();   // keeps the last measurement for the status line
        sendTextMessage(bridge.status().c_str());
#endif
#if SCFX_EMBEDDED_SC
        auto reply=owned(allocateMessage());
        if (!reply) return kResultFalse;
        auto text=runtime.status(testing ? nullptr : &preset.code);
        // Second line: what the plug-in is waiting for, when SC cannot start yet.
        const auto first=text.find('\n'), second=first==text.npos?text.npos:text.find('\n',first+1);
        if (second!=text.npos) {
            if (requested && !active) text.replace(first+1,second-first-1,"SC demandé · en attente de l'activation par l'hôte");
            else if (testing) text.replace(first+1,second-first-1,text.compare(first+1,9,"SC actif ")==0?
                "SC actif · signal de test 440 Hz":"SC · préparation du signal de test");
        }
        reply->setMessageID("direct-status");
        reply->getAttributes()->setBinary("text",text.data(),static_cast<uint32>(text.size()));
        return sendMessage(reply);
#endif
    }
#if SCFX_ROUTING
    if (action=="measure") {bridge.measureLatency(); return kResultOk;}
    if (action=="label") {
        const void* bytes=nullptr; uint32 size=0;
        if (msg->getAttributes()->getBinary("text",bytes,size)!=kResultOk || !bytes || size>512) return kResultFalse;
        bridge.setLabel(std::string(static_cast<const char*>(bytes),size));
        return kResultOk;
    }
    if (action=="route-start" || action=="chain-start") {
        chainMode=action=="chain-start";
        if (active && bridgeMode!=static_cast<int>(chainMode)) {
            if (chainMode) bridge.startChain(processSetup.sampleRate); else bridge.startRouting(processSetup.sampleRate);
            bridgeMode=static_cast<int>(chainMode);
        }
        return kResultOk;
    }
    // The user opened a port list or asked to refresh: the relay lists the ports once (and a relay
    // that failed is started again).
    if (action=="route-refresh") {bridge.refresh(); return kResultOk;}
    if (action=="route-list") {
        auto reply=owned(allocateMessage());
        if (!reply) return kResultFalse;
        auto list=bridge.ports();
        reply->setMessageID("route-ports");
        reply->getAttributes()->setBinary("ports",list.c_str(),static_cast<uint32>(list.size()+1));
        return sendMessage(reply);
    }
    if (action=="route-apply") {
        const void* bytes=nullptr; uint32 size=0;
        if (msg->getAttributes()->getBinary("selection",bytes,size)!=kResultOk ||
            !bytes || !size || size>8192) return kResultFalse;
        std::string value(static_cast<const char*>(bytes),size);
        if (!validSelection(value)) return kResultFalse;
        selection=std::move(value); bridge.selectRoutes(selection); return kResultOk;
    }
#endif
    if (action=="start" || action=="stop" || action=="test-on" || action=="test-off")
        logEvent("vst",{},"commande "+std::string(action)+(active?"":" (plug-in inactif)"));
    if (action=="stop") {routing=false; requested=false; testing=false; runtime.stop(); return kResultOk;}
    // Test signal: a 440 Hz sine compiled by sclang and played by the embedded scsynth, in place of
    // the function. The preset is not modified; stopping the test compiles the function again.
    if (action=="test-on" || action=="test-off") {
        testing=action=="test-on";
        if (!active) return kResultOk;
        if (testing) runtime.start(processSetup.sampleRate,kTestSignal);
        else if (requested) runtime.start(processSetup.sampleRate,preset.code);
        else runtime.stop();
        return kResultOk;
    }
    if (action!="start" && action!="evaluate" && action!="settings") return AudioEffect::notify(msg);
    const void* data=nullptr; uint32 size=0;
    if (msg->getAttributes()->getBinary("preset",data,size)!=kResultOk || !data ||
        !preset.decode({static_cast<const char*>(data),size})) return kInvalidArgument;
    runtime.setModulation(preset.modulation);
    if (action=="start" || action=="evaluate") testing=false;
    if (action=="start") {
        requested=true;
#if SCFX_EMBEDDED_SC
        if (active) runtime.start(processSetup.sampleRate,preset.code);
#endif
    }
    if (action=="evaluate") runtime.evaluate(preset.code);
    return kResultOk;
}
}
