#include "processor.h"
#include "state.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include <algorithm>
#include <cmath>

using namespace Steinberg;
using namespace Steinberg::Vst;
namespace timox::scfx {
#ifndef SCFX_DIRECT
namespace { constexpr uint32 kMaxLatency=4*48000*4; }   // beyond 4 s at 192 kHz is not a measurement
#endif
tresult PLUGIN_API Processor::initialize(FUnknown* host) {
    auto result=AudioEffect::initialize(host);
    if (result==kResultOk) {
        addAudioInput(STR16("Input"),SpeakerArr::kStereo);
        addAudioOutput(STR16("Output"),SpeakerArr::kStereo);
    }
    return result;
}
tresult PLUGIN_API Processor::setBusArrangements(SpeakerArrangement* in,int32 ni,SpeakerArrangement* out,int32 no) {
    return ni==1 && no==1 && in[0]==SpeakerArr::kStereo && out[0]==in[0] ? kResultTrue : kResultFalse;
}
void Processor::restore() {
#ifndef SCFX_DIRECT
    // The track is a TimoxVasio client as long as the plug-in is active; what processes it is another
    // client wired in TimoxVasio. Chain mode (IN -> OUT, track untouched) survives from older projects.
    if (active) {
        if (chainMode) runtime.startChain(processSetup.sampleRate,{});
        else runtime.startRouting(processSetup.sampleRate);
    }
    return;
#endif
    Preset local;
    if (active && (requested || (preset.automatic && loadLocal(presetPath(preset.name),local) && local.code==preset.code)))
        runtime.start(processSetup.sampleRate,preset.code);
}
tresult PLUGIN_API Processor::setActive(TBool value) {
    if (active!=bool(value)) {
        active=value;
        if (active) restore(); else runtime.stop();
    }
    return AudioEffect::setActive(value);
}
tresult PLUGIN_API Processor::setState(IBStream* stream) {
    Preset restored;
    if (!readState(stream,restored)) return kResultFalse;
    if (active) runtime.stop();
#ifndef SCFX_DIRECT
    readRouting(stream,routing,selection);
    chainMode=0;
    if (routing) { IBStreamer reader(stream,kLittleEndian); uint32 mode=0;
        if (reader.readInt32u(mode) && mode<=2) chainMode=mode?1:0;
        uint32 frames=0;
        latency.store(reader.readInt32u(frames) && frames<=kMaxLatency ? frames : 0); }
    routing=true;
    runtime.selectRoutes(selection);
#endif
    preset=std::move(restored);
    requested=false;
#ifdef SCFX_DIRECT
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
#ifdef SCFX_DIRECT
    for (unsigned i=0;i<preset.macros.size();++i) preset.macros[i]=runtime.macro(i);
#endif
    auto data=preset.encode();
    IBStreamer writer(stream,kLittleEndian);
    if (!writer.writeInt32u(static_cast<uint32>(data.size())) || writer.writeRaw(data.data(),data.size())!=data.size()) return kResultFalse;
#ifndef SCFX_DIRECT
    if (routing && (!writer.writeInt32u(static_cast<uint32>(selection.size())) ||
        writer.writeRaw(selection.data(),selection.size())!=selection.size() || !writer.writeInt32u(chainMode) ||
        !writer.writeInt32u(latency.load()))) return kResultFalse;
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
#ifdef SCFX_DIRECT
                else if (id>=1 && id<=preset.macros.size()) runtime.setMacro(id-1,normalized);
#endif
            }
        }
    }
    if (data.numInputs && data.numOutputs && data.numSamples>0 && data.inputs[0].numChannels==2 && data.outputs[0].numChannels==2) {
        runtime.process(data.inputs[0].channelBuffers32,data.outputs[0].channelBuffers32,data.numSamples);
        data.outputs[0].silenceFlags=0;
    }
    return kResultOk;
}
tresult PLUGIN_API Processor::notify(IMessage* msg) {
    if (!msg || !msg->getMessageID()) return kInvalidArgument;
    std::string_view action=msg->getMessageID();
    if (action=="status") {
#ifdef SCFX_DIRECT
        auto reply=owned(allocateMessage());
        if (!reply) return kResultFalse;
        auto text=runtime.status();
        reply->setMessageID("direct-status");
        reply->getAttributes()->setBinary("text",text.data(),static_cast<uint32>(text.size()));
        return sendMessage(reply);
#else
        // A new measurement becomes the announced latency; the controller asks the host to re-read it.
        const auto measured=runtime.takeLatency();
        if (measured>=0 && static_cast<uint32>(measured)<=kMaxLatency && static_cast<uint32>(measured)!=latency.load()) {
            latency.store(static_cast<uint32>(measured));
            if (auto changed=owned(allocateMessage())) {
                changed->setMessageID("latency-changed");
                changed->getAttributes()->setInt("frames",measured);
                sendMessage(changed);
            }
        }
        return sendTextMessage(runtime.status().c_str());
#endif
    }
    #ifndef SCFX_DIRECT
    if (action=="measure") {runtime.measureLatency(); return kResultOk;}
    if (action=="label") {
        const void* bytes=nullptr; uint32 size=0;
        if (msg->getAttributes()->getBinary("text",bytes,size)!=kResultOk || !bytes || size>512) return kResultFalse;
        runtime.setLabel(std::string(static_cast<const char*>(bytes),size));
        return kResultOk;
    }
    if (action=="route-start") {
        if (active && (!routing || chainMode)) runtime.startRouting(processSetup.sampleRate);
        chainMode=0; routing=true; requested=false; return kResultOk;
    }
    if (action=="chain-start") {
        if (active && (!routing || chainMode!=1)) runtime.startChain(processSetup.sampleRate,{});
        chainMode=1;
        routing=true; requested=false; return kResultOk;
    }
    if (action=="route-list") {
        auto reply=owned(allocateMessage());
        if (!reply) return kResultFalse;
        auto list=routing?runtime.ports():std::string{};
        reply->setMessageID("route-ports");
        reply->getAttributes()->setBinary("ports",list.c_str(),static_cast<uint32>(list.size()+1));
        return sendMessage(reply);
    }
    if (action=="route-apply") {
        const void* bytes=nullptr; uint32 size=0;
        if (!routing || msg->getAttributes()->getBinary("selection",bytes,size)!=kResultOk ||
            !bytes || !size || size>8192) return kResultFalse;
        std::string value(static_cast<const char*>(bytes),size);
        if (!validSelection(value)) return kResultFalse;
        selection=std::move(value); runtime.selectRoutes(selection); return kResultOk;
    }
#endif
#ifndef SCFX_DIRECT
    // Stop removes this instance's own cables; the client stays visible so the patchbay keeps working.
    if (action=="stop") {selection="-\n-"; runtime.selectRoutes(selection); return kResultOk;}
#else
    if (action=="stop") {routing=false; requested=false; runtime.stop(); return kResultOk;}
#endif
    if (action!="start" && action!="evaluate" && action!="settings") return AudioEffect::notify(msg);
    const void* data=nullptr; uint32 size=0;
    if (msg->getAttributes()->getBinary("preset",data,size)!=kResultOk || !data ||
        !preset.decode({static_cast<const char*>(data),size})) return kInvalidArgument;
    if (action=="start") {
        requested=true;
#ifdef SCFX_DIRECT
        if (active) runtime.start(processSetup.sampleRate,preset.code);
#endif
    }
    if (action=="evaluate") runtime.evaluate(preset.code);
    return kResultOk;
}
}
