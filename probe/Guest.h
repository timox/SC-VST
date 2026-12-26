#pragma once
#include <algorithm>
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "public.sdk/source/common/memorystream.h"
#include <atomic>
#include <deque>
#include <vector>
#include <memory>
#include <cstring>
#include <cmath>

namespace timox::probe {
using namespace Steinberg;
using namespace Steinberg::Vst;
using Module=VST3::Hosting::Module;
static DECLARE_UID(ProbeUid,0x83C38E51,0xFBBE4D46,0xADEA8284,0x3F392FF1);
struct Provider final:PlugProvider {
    using PlugProvider::PlugProvider;
    using PlugProvider::setupPlugin;
};

struct Control {
    ParameterInfo info{};
    std::string name;
    std::atomic<double> pending{-1},feedback{-1};
    double value=0;
    unsigned flash=0;
    bool fromOutput=false;
    void change(double v,bool output) {
        if(!std::isfinite(v)) return;
        value=std::clamp(v,0.,1.);
        flash=18;fromOutput=output;
        if(!output) pending.store(value);
    }
};

// All guest objects live on the host's UI thread. Only the audio callback
// drains pending edits and writes feedback, one latest value per parameter.
struct Guest final : IComponentHandler {
    Module::Ptr module;
    IPtr<HostApplication> host=owned(new HostApplication);
    std::unique_ptr<Provider> provider;
    IPtr<IComponent> component;
    IPtr<IEditController> controller;
    IPtr<IAudioProcessor> audio;
    std::string name,uid;
    std::deque<Control> controls;
    ParameterChanges incoming,outgoing;
    std::atomic<int32> requested{0};
    std::atomic<bool> dirty{false};
    bool active=false,playing=false;
    static constexpr uint32 maxDelay=262144;

    tresult PLUGIN_API queryInterface(const TUID id,void** p) override {
        *p=nullptr;
        if(!FUnknownPrivate::iidEqual(id,IComponentHandler::iid) &&
           !FUnknownPrivate::iidEqual(id,FUnknown::iid)) return kNoInterface;
        *p=static_cast<IComponentHandler*>(this);return kResultOk;
    }
    uint32 PLUGIN_API addRef() override {return 1;}
    uint32 PLUGIN_API release() override {return 1;}
    tresult PLUGIN_API beginEdit(ParamID) override {return kResultOk;}
    tresult PLUGIN_API endEdit(ParamID) override {return kResultOk;}
    tresult PLUGIN_API performEdit(ParamID id,ParamValue v) override {
        for(auto& c:controls) if(c.info.id==id) {
            c.change(v,false);dirty=true;return kResultOk;
        }
        return kResultFalse;
    }
    tresult PLUGIN_API restartComponent(int32 flags) override {
        requested.fetch_or(flags);return kResultOk;
    }
    void poll() {
        auto flags=requested.fetch_and(~(kParamValuesChanged|kParamTitlesChanged));
        if(flags&kParamTitlesChanged) {
            for(int i=0;i<controller->getParameterCount();++i) {
                ParameterInfo p{};
                if(controller->getParameterInfo(i,p)!=kResultOk) continue;
                for(auto& c:controls) if(c.info.id==p.id) {
                    c.info=p;c.name=StringConvert::convert(p.title);break;
                }
            }
        }
        for(auto& c:controls) {
            if(c.flash) --c.flash;
            auto v=c.feedback.exchange(-1);
            if(v>=0 && c.pending.load()<0) {
                c.change(v,true);
                controller->setParamNormalized(c.info.id,c.value);
            } else if(flags&(kParamValuesChanged|kParamTitlesChanged)) {
                auto value=controller->getParamNormalized(c.info.id);
                if(c.value!=value && std::isfinite(value)) {c.value=value;c.flash=18;c.fromOutput=true;}
            }
        }
    }
    bool open(const std::string& path,const std::string& savedID,const std::string& blob) {
        std::string error;
        module=Module::create(path,error);
        if(!module) return false;
        const auto& factory=module->getFactory();
        for(auto& info:factory.classInfos()) {
            if(info.category()!=kVstAudioEffectClass || info.ID()==VST3::UID(ProbeUid)) continue;
            name=info.name();uid=info.ID().toString();
            provider=std::make_unique<Provider>(factory,info);
            if(!provider->setupPlugin(host)) return false;
            component=provider->getComponentPtr();controller=provider->getControllerPtr();
            audio=FUnknownPtr<IAudioProcessor>(component);
            if(!controller || !audio || component->getBusCount(kAudio,kInput)!=1 ||
               component->getBusCount(kAudio,kOutput)!=1 || audio->canProcessSampleSize(kSample32)!=kResultOk)
                return false;
            controller->setComponentHandler(this);
            if(savedID==uid && !blob.empty()) {
                MemoryStream data(const_cast<char*>(blob.data()),blob.size());
                if(component->setState(&data)!=kResultOk) return false;
            }
            MemoryStream state;
            if(component->getState(&state)==kResultOk) {
                state.seek(0,IBStream::kIBSeekSet,nullptr);
                controller->setComponentState(&state);
            }
            int count=controller->getParameterCount();
            if(count<0 || count>16384) return false;
            for(int i=0;i<count;++i) {
                ParameterInfo p{};
                if(controller->getParameterInfo(i,p)!=kResultOk) continue;
                controls.emplace_back();
                auto& c=controls.back();
                c.info=p;c.name=StringConvert::convert(p.title);
                c.value=controller->getParamNormalized(p.id);
            }
            incoming.setMaxParameters(count);outgoing.setMaxParameters(count);
            return true;
        }
        return false;
    }
    void play(bool on) {
        if(active && playing!=on) {audio->setProcessing(on);playing=on;}
    }
    void stop() {
        play(false);
        if(active) component->setActive(false);
        active=false;
    }
    bool prepare(ProcessSetup setup,bool enable,bool run) {
        stop();
        SpeakerArrangement a=SpeakerArr::kStereo,b=a;
        if(audio->setBusArrangements(&a,1,&b,1)!=kResultOk ||
           audio->setupProcessing(setup)!=kResultOk) return false;
        component->activateBus(kAudio,kInput,0,true);
        component->activateBus(kAudio,kOutput,0,true);
        if(enable) {
            if(component->setActive(true)!=kResultOk) return false;
            active=true;play(run);
        }
        return audio->getLatencySamples()<=maxDelay;
    }
    bool process(ProcessData& outer,float** src,float** dst) {
        incoming.clearQueue();outgoing.clearQueue();
        for(auto& c:controls) {
            auto v=c.pending.exchange(-1);
            if(v<0) continue;
            int32 q,j;
            incoming.addParameterData(c.info.id,q)->addPoint(0,v,j);
        }
        AudioBusBuffers in,out;
        in.numChannels=out.numChannels=2;in.channelBuffers32=src;out.channelBuffers32=dst;
        in.silenceFlags=outer.inputs[0].silenceFlags;
        ProcessData d{};
        d.inputs=&in;d.outputs=&out;d.numInputs=d.numOutputs=1;d.numSamples=outer.numSamples;
        d.inputParameterChanges=&incoming;d.outputParameterChanges=&outgoing;
        d.processContext=outer.processContext;d.processMode=outer.processMode;
        if(!active || audio->process(d)!=kResultOk) return false;
        for(int ch=0;ch<2;++ch) if(out.silenceFlags&(1u<<ch)) std::fill_n(dst[ch],d.numSamples,0.f);
        for(int32 i=0;i<outgoing.getParameterCount();++i) {
            auto q=outgoing.getParameterData(i);
            int32 offset;double v;
            if(!q || !q->getPointCount() || q->getPoint(q->getPointCount()-1,offset,v)!=kResultOk) continue;
            for(auto& c:controls) if(c.info.id==q->getParameterId()) {c.feedback=v;break;}
        }
        return true;
    }
    ~Guest() {
        stop();
        if(controller) controller->setComponentHandler(nullptr);
        audio=nullptr;controller=nullptr;component=nullptr;provider.reset();
    }
};
}
