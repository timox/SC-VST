#include "processor.h"
#include "state.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include <algorithm>
#include <cmath>

using namespace Steinberg;
using namespace Steinberg::Vst;
namespace timox::scfx {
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
    if (routing && active) {runtime.startRouting(processSetup.sampleRate); return;}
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
    runtime.selectRoutes(selection);
#endif
    preset=std::move(restored);
    requested=false;
    wet.store(preset.wet);
    runtime.setMix(preset.wet);
    restore();
    return kResultOk;
}
tresult PLUGIN_API Processor::getState(IBStream* stream) {
    if (!stream) return kResultFalse;
    preset.wet=wet.load();
    auto data=preset.encode();
    IBStreamer writer(stream,kLittleEndian);
    if (!writer.writeInt32u(static_cast<uint32>(data.size())) || writer.writeRaw(data.data(),data.size())!=data.size()) return kResultFalse;
#ifndef SCFX_DIRECT
    if (routing && (!writer.writeInt32u(static_cast<uint32>(selection.size())) ||
        writer.writeRaw(selection.data(),selection.size())!=selection.size())) return kResultFalse;
#endif
    return kResultOk;
}
tresult PLUGIN_API Processor::process(ProcessData& data) {
    if (auto* changes=data.inputParameterChanges) {
        for (int32 i=0;i<changes->getParameterCount();++i) {
            auto* q=changes->getParameterData(i);
            int32 offset; ParamValue value;
            if (q && q->getParameterId()==kWet && q->getPointCount() &&
                q->getPoint(q->getPointCount()-1,offset,value)==kResultOk && std::isfinite(value)) {
                wet.store(static_cast<float>(std::clamp(value,0.,1.)));
                runtime.setMix(wet.load());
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
    if (action=="status") return sendTextMessage(runtime.status().c_str());
    #ifndef SCFX_DIRECT
    if (action=="route-start") {
        if (!routing && active) runtime.startRouting(processSetup.sampleRate);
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
    if (action=="stop") {routing=false; requested=false; runtime.stop(); return kResultOk;}
    if (action!="start" && action!="evaluate" && action!="settings") return AudioEffect::notify(msg);
    const void* data=nullptr; uint32 size=0;
    if (msg->getAttributes()->getBinary("preset",data,size)!=kResultOk || !data ||
        !preset.decode({static_cast<const char*>(data),size})) return kInvalidArgument;
    if (action=="start") {routing=false; requested=true; if (active) runtime.start(processSetup.sampleRate,preset.code);}
    if (action=="evaluate") runtime.evaluate(preset.code);
    return kResultOk;
}
}
