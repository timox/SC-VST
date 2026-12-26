#include "../dsp/AnalyzerBus.h"
#include "ids.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "public.sdk/source/common/pluginview.h"
#include "public.sdk/source/main/pluginfactory_constexpr.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "base/source/fstreamer.h"
#include "../dsp/Modulation.h"
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace timox::scfx;
namespace timox::analyzer {
constexpr ParamID busId=0, gainId=1, bypassId=2,referenceId=3;
using Controls=std::array<float,4>;
static bool load(IBStream* stream,Controls& result) {
    if(!stream) return false;
    IBStreamer reader(stream,kLittleEndian);
    uint32 tag=0;
    if(!reader.readInt32u(tag) || tag!=0x31414353) return false;
    for(auto& v:result) if(!reader.readFloat(v) || !(v>=0 && v<=1)) return false;
    return true;
}
struct Reading {
    Features values{};
    uint32 status=0;
    Difference change{};
    bool compared=false;
};
class Analyzer final:public AudioEffect {
    AnalyzerBus output;
    FeatureDetector detector;
    SpectralMeter spectrum;
    std::array<std::atomic<float>,16> deltas{};
    std::atomic<bool> compared{false};
    std::array<std::array<float,64>,2> samples{};
    unsigned index=0;
    std::array<std::atomic<float>,4> controls{};
    std::array<std::atomic<float>,8> meters{};
    std::atomic<uint32> status{0};
    void reset() {
        output.release();index=0;detector={};spectrum={};compared=false;
        for(auto& d:deltas) d.store(0);status.store(0);
        for(auto& m:meters) m.store(0);
    }
public:
    Analyzer(){
        setControllerClass(AnalyzerControllerUid);
        controls[0]=0;controls[1]=0.5f;controls[2]=0;controls[3]=0;
        reset();
    }
    static FUnknown* create(void*) {return static_cast<IAudioProcessor*>(new Analyzer);}
    tresult PLUGIN_API initialize(FUnknown* host) override {
        auto result=AudioEffect::initialize(host);
        if(result==kResultOk) {
            addAudioInput(STR16("Input"),SpeakerArr::kStereo);
            addAudioOutput(STR16("Output"),SpeakerArr::kStereo);
        }
        return result;
    }
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement* in,int32 ni,SpeakerArrangement* out,int32 no) override {
        if(ni!=1 || no!=1 || in[0]!=out[0] || (in[0]!=SpeakerArr::kMono && in[0]!=SpeakerArr::kStereo))
            return kResultFalse;
        return AudioEffect::setBusArrangements(in,ni,out,no);
    }
    tresult PLUGIN_API setActive(TBool value) override {
        reset();return AudioEffect::setActive(value);
    }
    tresult PLUGIN_API setProcessing(TBool value) override {
        if(!value) reset();
        return kResultOk;
    }
    tresult PLUGIN_API setState(IBStream* stream) override {
        Controls values{};
        if(!load(stream,values)) return kResultFalse;
        for(unsigned i=0;i<values.size();++i) controls[i]=values[i];
        return kResultOk;
    }
    tresult PLUGIN_API getState(IBStream* stream) override {
        if(!stream) return kInvalidArgument;
        IBStreamer writer(stream,kLittleEndian);
        if(!writer.writeInt32u(0x31414353)) return kResultFalse;
        for(auto& control:controls) if(!writer.writeFloat(control.load())) return kResultFalse;
        return kResultOk;
    }
    tresult PLUGIN_API notify(IMessage* msg) override {
        if(!msg || !msg->getMessageID() || std::strcmp(msg->getMessageID(),"read"))
            return AudioEffect::notify(msg);
        auto reply=owned(allocateMessage());
        if(!reply) return kResultFalse;
        Reading reading;
        for(unsigned i=1;i<8;++i) reading.values[i]=meters[i].load();
        reading.status=status.load();
        reading.compared=compared.load();
        reading.change.level=deltas[0].load();reading.change.crest=deltas[1].load();
        reading.change.width=deltas[2].load();reading.change.distance=deltas[3].load();
        for(unsigned i=0;i<12;++i) reading.change.shift[i]=deltas[4+i].load();
        reply->setMessageID("analysis");
        reply->getAttributes()->setBinary("values",&reading,sizeof reading);
        return sendMessage(reply);
    }
    tresult PLUGIN_API process(ProcessData& data) override {
        if(auto changes=data.inputParameterChanges) {
            for(int32 i=0;i<changes->getParameterCount();++i) {
                auto q=changes->getParameterData(i);
                int32 offset;ParamValue v;
                if(q && q->getParameterId()<controls.size() && q->getPointCount() &&
                    q->getPoint(q->getPointCount()-1,offset,v)==kResultOk && std::isfinite(v))
                    controls[q->getParameterId()]=float(std::clamp(v,0.,1.));
            }
        }
        if(!data.numOutputs || !data.numInputs || data.numSamples<=0) return kResultOk;
        auto& in=data.inputs[0];auto& out=data.outputs[0];
        if(in.numChannels<1 || in.numChannels>2 || out.numChannels!=in.numChannels ||
           !in.channelBuffers32 || !out.channelBuffers32) return kResultFalse;
        out.silenceFlags=in.silenceFlags;
        for(int ch=0;ch<in.numChannels;++ch) {
            auto src=in.channelBuffers32[ch],dst=out.channelBuffers32[ch];
            if(!dst) continue;
            if(!src || (in.silenceFlags&(1u<<ch))) std::fill_n(dst,data.numSamples,0.f);
            else if(dst!=src) std::copy_n(src,data.numSamples,dst);
        }
        if(controls[bypassId].load()>=0.5f) {reset();return kResultOk;}
        const unsigned bus=1+unsigned(std::lround(controls[busId].load()*7));
        const float gain=std::pow(10.f,(controls[gainId].load()*48-24)/20.f);
        Spectrum after;
        Features peaks{};
        bool complete=false;
        for(int i=0;i<data.numSamples;++i) {
            for(int c=0;c<2;++c) {
                int ch=c%in.numChannels;
                const auto* src=in.channelBuffers32[ch];
                samples[c][index]=src && !(in.silenceFlags&(1u<<ch))?src[i]:0.f;
            }
            if(++index<64) continue;
            index=0;complete=true;
            after=spectrum.measure(samples,processSetup.sampleRate);
            for(auto& channel:samples) for(float& x:channel) x*=gain;
            const auto v=detector.measure(samples,processSetup.sampleRate);
            for(unsigned s=1;s<8;++s) peaks[s]=s==Pitch?v[s]:std::max(peaks[s],v[s]);
        }
        if(complete) {
            const unsigned ref=unsigned(std::lround(controls[referenceId].load()*8));
            Spectrum before;
            Features ignore{};
            const bool valid=ref && ref!=bus && output.read(ref,ignore,&before);
            const auto change=valid?difference(before,after):Difference{};
            compared.store(valid);
            deltas[0]=change.level;deltas[1]=change.crest;deltas[2]=change.width;deltas[3]=change.distance;
            for(unsigned i=0;i<12;++i) deltas[4+i]=change.shift[i];
            peaks[ColorChange]=change.distance;
            peaks[Louder]=change.level/18.f;peaks[Quieter]=-change.level/18.f;
            peaks[Wider]=change.width;peaks[Narrower]=-change.width;
            peaks[Punchier]=change.crest/12.f;peaks[Flatter]=-change.crest/12.f;
            for(unsigned i=8;i<12;++i) peaks[SpectralRise]+=change.shift[i];
            // Scale modulation only. Keep the chart and numerical readouts calibrated.
            for(unsigned s=ColorChange;s<SourceCount;++s) peaks[s]*=gain;
            const bool sent=output.publish(bus,peaks,after);
            status.store(sent?1:output.ready()?2:3);
            for(unsigned s=1;s<8;++s) meters[s].store(peaks[s]);
        }
        return kResultOk;
    }
};

class AnalyzerController final: public EditController {
public:
    Reading reading{};
    static FUnknown* create(void*) {return static_cast<IEditController*>(new AnalyzerController);}
    tresult PLUGIN_API initialize(FUnknown* host) override {
        auto result=EditController::initialize(host);
        if(result!=kResultOk) return result;
        auto list=new StringListParameter(STR16("Bus"),busId);
        for(char16_t c=u'A';c<=u'H';++c) {
            TChar label[2]={static_cast<TChar>(c),0};
            list->appendString(label);
        }
        parameters.addParameter(list);
        auto reference=new StringListParameter(STR16("Compare with"),referenceId);
        reference->appendString(STR16("Off"));
        for(char16_t c=u'A';c<=u'H';++c) {
            TChar label[2]={static_cast<TChar>(c),0};
            reference->appendString(label);
        }
        parameters.addParameter(reference);
        parameters.addParameter(new RangeParameter(STR16("Sensitivity"),gainId,STR16("dB"),-24.,24.,0.));
        parameters.addParameter(STR16("Bypass"),nullptr,1,0.,ParameterInfo::kCanAutomate|ParameterInfo::kIsBypass,bypassId);
        return kResultOk;
    }
    tresult PLUGIN_API setComponentState(IBStream* stream) override {
        Controls values{};
        if(!load(stream,values)) return kResultFalse;
        for(unsigned i=0;i<values.size();++i) setParamNormalized(i,values[i]);
        return kResultOk;
    }
    tresult PLUGIN_API notify(IMessage* msg) override {
        if(msg && msg->getMessageID() && !std::strcmp(msg->getMessageID(),"analysis")) {
            const void* p=nullptr; uint32 size=0;
            if(msg->getAttributes()->getBinary("values",p,size)!=kResultOk || !p || size!=sizeof reading)
                return kResultFalse;
            std::memcpy(&reading,p,size);
            return kResultOk;
        }
        return EditController::notify(msg);
    }
    IPlugView* PLUGIN_API createView(FIDString view) override;
};
}
#include "View.h"
using namespace timox::analyzer;
BEGIN_FACTORY_DEF("TimoxVasio","https://github.com/timox/SC-VST","",2)
DEF_CLASS(AnalyzerUid,Steinberg::PClassInfo::kManyInstances,kVstAudioEffectClass,
          "Timox SC Analyzer",0,"Fx|Analyzer",SCFX_VERSION,kVstVersionString,Analyzer::create,nullptr)
DEF_CLASS(AnalyzerControllerUid,Steinberg::PClassInfo::kManyInstances,kVstComponentControllerClass,
          "Timox SC Analyzer Controller",0,"",SCFX_VERSION,kVstVersionString,AnalyzerController::create,nullptr)
END_FACTORY
