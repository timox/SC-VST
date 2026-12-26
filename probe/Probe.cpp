#include "public.sdk/source/vst/vstsinglecomponenteffect.h"
#include "public.sdk/source/common/pluginview.h"
#include "public.sdk/source/main/pluginfactory_constexpr.h"
#include "base/source/fstreamer.h"
#include "Guest.h"
#include "../dsp/AnalyzerBus.h"
#include "../dsp/Modulation.h"
#include <thread>
#include <filesystem>

namespace timox::probe {
using namespace timox::scfx;
enum : ParamID { Listen,Bus,Sensitivity,Bypass,Count };
using Block=std::array<std::array<float,64>,2>;
struct Analysis {
    SpectralMeter input,output;
    FeatureDetector detector;
    Block x{},y{};
    unsigned index=0;
};
class Probe final:public SingleComponentEffect {
    AnalyzerBus sender;
    Analysis analysis;
    std::array<std::vector<float>,2> src,dst,delay;
    uint32 pos=0;
    bool enabled=false,running=false;
    std::atomic_flag busy=ATOMIC_FLAG_INIT;
    // The audio thread never waits for a guest replacement or state snapshot.
    struct Access {
        Probe& p;
        Access(Probe& owner):p(owner) {while(p.busy.test_and_set()) std::this_thread::yield();}
        ~Access(){p.busy.clear();}
    };
    void reset() {
        analysis={};pos=0;sender.release();status=0;
        for(auto& d:delay) d.assign(Guest::maxDelay+1,0.f);
        for(auto& v:meters) v=0;
    }
    void restart() {
        if(componentHandler) componentHandler->restartComponent(kLatencyChanged);
    }
    void analyze(int n,float gain,unsigned bus) {
        auto& m=analysis;
        Features peaks{};
        Spectrum before,after;
        bool complete=false;
        for(int i=0;i<n;++i) {
            for(int c=0;c<2;++c) {
                m.x[c][m.index]=src[c][i];m.y[c][m.index]=dst[c][i];
            }
            if(++m.index!=64) continue;
            complete=true;m.index=0;
            before=m.input.measure(m.x,processSetup.sampleRate);
            after=m.output.measure(m.y,processSetup.sampleRate);
            for(auto& channel:m.y) for(auto& v:channel) v*=gain;
            auto signal=m.detector.measure(m.y,processSetup.sampleRate);
            for(unsigned k=1;k<=7;++k) peaks[k]=k==Pitch?signal[k]:std::max(peaks[k],signal[k]);
        }
        if(!complete) return;
        auto d=difference(before,after);
        mapChange(peaks,d,gain);
        meters[0]=d.level;meters[1]=d.crest;meters[2]=d.width;meters[3]=d.distance;
        for(int i=0;i<12;++i) {
            meters[4+i]=before.bands[i];meters[16+i]=after.bands[i];
        }
        if(bus) status=sender.publish(bus,peaks,after)?1:2;
        else {sender.release();status=0;}
    }
    void dry(ProcessData& d) {
        auto& in=d.inputs[0];auto& out=d.outputs[0];
        out.silenceFlags=in.silenceFlags;
        for(int c=0;c<2;++c) {
            auto a=in.channelBuffers32[c],b=out.channelBuffers32[c];
            if(in.silenceFlags&(1u<<c)) std::fill_n(b,d.numSamples,0.f);
            else if(a!=b) std::copy_n(a,d.numSamples,b);
        }
    }
public:
    std::shared_ptr<Guest> guest;
    std::string savedName,savedID,blob;
    std::array<std::atomic<float>,Count> knobs{};
    std::array<std::atomic<float>,28> meters{};
    std::atomic<uint32> latency{0},tail{0};
    std::atomic<int> status{0};
    Probe() {
        for(auto& k:knobs) k=0;
        knobs[Sensitivity]=0.5f;
        reset();
    }
    static FUnknown* create(void*) {return static_cast<IAudioProcessor*>(new Probe);}
    tresult PLUGIN_API initialize(FUnknown* context) override {
        auto r=SingleComponentEffect::initialize(context);
        if(r!=kResultOk) return r;
        addAudioInput(STR16("Stereo In"),SpeakerArr::kStereo);
        addAudioOutput(STR16("Stereo Out"),SpeakerArr::kStereo);
        processContextRequirements.needTempo().needProjectTimeMusic().needTransportState().needTimeSignature().needCycleMusic();
        auto listen=new StringListParameter(STR16("Monitor"),Listen);
        listen->appendString(STR16("Wet"));listen->appendString(STR16("Aligned dry"));listen->appendString(STR16("Difference"));
        parameters.addParameter(listen);
        auto bus=new StringListParameter(STR16("Analyzer bus"),Bus);
        bus->appendString(STR16("Off"));
        for(int i=0;i<8;++i) {
            TChar label[]={static_cast<TChar>('A'+i),0};bus->appendString(label);
        }
        parameters.addParameter(bus);
        parameters.addParameter(new RangeParameter(STR16("Sensitivity"),Sensitivity,STR16("dB"),-24.,24.,0.));
        parameters.addParameter(STR16("Bypass"),nullptr,1,0.,ParameterInfo::kCanAutomate|ParameterInfo::kIsBypass,Bypass);
        return kResultOk;
    }
    tresult PLUGIN_API terminate() override {
        guest.reset();sender.release();return SingleComponentEffect::terminate();
    }
    bool replace(const std::string& path) {
        std::shared_ptr<Guest> next;
        if(!path.empty()) {
            next=std::make_shared<Guest>();
            if(!next->open(path,savedID,blob) || !next->prepare(processSetup,enabled,running)) return false;
        }
        {
            Access guard(*this);
            guest.swap(next);reset();
            latency=guest?guest->audio->getLatencySamples():0;
            tail=guest?guest->audio->getTailSamples():0;
            savedName.clear();savedID.clear();blob.clear();
        }
        next.reset();restart();return true;
    }
    void tick() {
        if(!guest) return;
        guest->poll();
        if(guest->dirty.exchange(false)) {
            FUnknownPtr<IComponentHandler2> handler(componentHandler);
            if(handler) handler->setDirty(true);
        }
        if(guest->requested.fetch_and(~kLatencyChanged)&kLatencyChanged) {
            auto n=guest->audio->getLatencySamples();
            if(n<=Guest::maxDelay && n!=latency) {
                {Access guard(*this);latency=n;reset();}
                restart();
            }
        }
    }
    uint32 PLUGIN_API getLatencySamples() override {return latency;}
    uint32 PLUGIN_API getTailSamples() override {return tail;}
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement* in,int32 ni,SpeakerArrangement* out,int32 no) override {
        return ni==1 && no==1 && in && out && in[0]==SpeakerArr::kStereo && out[0]==SpeakerArr::kStereo?kResultOk:kResultFalse;
    }
    tresult PLUGIN_API setupProcessing(ProcessSetup& s) override {
        if(s.maxSamplesPerBlock<1 || s.maxSamplesPerBlock>1048576 || !(s.sampleRate>0) ||
           SingleComponentEffect::setupProcessing(s)!=kResultOk) return kResultFalse;
        for(auto& channel:src) channel.resize(s.maxSamplesPerBlock);
        for(auto& channel:dst) channel.resize(s.maxSamplesPerBlock);
        if(guest && !guest->prepare(s,enabled,running)) return kResultFalse;
        if(guest) latency=guest->audio->getLatencySamples();
        return kResultOk;
    }
    tresult PLUGIN_API setActive(TBool value) override {
        enabled=value;reset();
        if(guest && !guest->prepare(processSetup,enabled,running)) return kResultFalse;
        if(guest) latency=guest->audio->getLatencySamples();
        return kResultOk;
    }
    tresult PLUGIN_API setProcessing(TBool value) override {
        running=value;
        if(guest) guest->play(value);
        if(!running) {sender.release();status=0;}
        return kResultOk;
    }
    tresult PLUGIN_API getState(IBStream* stream) override {
        if(!stream) return kInvalidArgument;
        IBStreamer writer(stream,kLittleEndian);
        if(!writer.writeInt32u(0x31425053)) return kResultFalse;
        for(auto& k:knobs) if(!writer.writeFloat(k.load())) return kResultFalse;
        auto name=savedName,id=savedID,data=blob;
        if(guest) {
            name=guest->name;id=guest->uid;
            MemoryStream temp;
            if(guest->component->getState(&temp)==kResultOk && temp.getSize()>0) {
                if(temp.getSize()>16777216) return kResultFalse;
                data.assign(temp.getData(),temp.getSize());
            }
        }
        for(auto s:{&name,&id,&data}) if(!writer.writeInt32u(uint32(s->size())) ||
            (!s->empty() && writer.writeRaw(s->data(),int32(s->size()))!=int32(s->size()))) return kResultFalse;
        return kResultOk;
    }
    tresult PLUGIN_API setState(IBStream* stream) override {
        if(!stream) return kInvalidArgument;
        IBStreamer reader(stream,kLittleEndian);
        uint32 tag=0;
        if(!reader.readInt32u(tag) || tag!=0x31425053) return kResultFalse;
        float values[Count];
        for(auto& v:values) if(!reader.readFloat(v) || !(v>=0 && v<=1)) return kResultFalse;
        std::string name,id,data;
        for(auto s:{&name,&id,&data}) {
            uint32 size;
            if(!reader.readInt32u(size) || size>(s==&data?16777216u:1024u)) return kResultFalse;
            s->resize(size);
            if(size && reader.readRaw(s->data(),size)!=int32(size)) return kResultFalse;
        }
        // Never load a native library named by untrusted project data.
        if(guest && guest->uid==id && !data.empty()) {
            MemoryStream mem(data.data(),data.size());
            if(guest->component->setState(&mem)!=kResultOk) return kResultFalse;
            mem.seek(0,IBStream::kIBSeekSet,nullptr);guest->controller->setComponentState(&mem);
            guest->requested.fetch_or(kParamValuesChanged);
        } else {
            if(guest) replace("");
            savedName=name;savedID=id;blob=std::move(data);
        }
        for(ParamID i=0;i<Count;++i) {knobs[i]=values[i];setParamNormalized(i,values[i]);}
        return kResultOk;
    }
    tresult PLUGIN_API process(ProcessData& d) override {
        if(auto changes=d.inputParameterChanges) for(int32 i=0;i<changes->getParameterCount();++i) {
            auto q=changes->getParameterData(i);
            int32 offset;double v;
            if(q && q->getParameterId()<Count && q->getPointCount() &&
               q->getPoint(q->getPointCount()-1,offset,v)==kResultOk && std::isfinite(v))
                knobs[q->getParameterId()]=float(std::clamp(v,0.,1.));
        }
        if(!d.numInputs || !d.numOutputs || d.numSamples<=0) return kResultOk;
        if(d.symbolicSampleSize!=kSample32 || d.inputs[0].numChannels!=2 || d.outputs[0].numChannels!=2 ||
           size_t(d.numSamples)>src[0].size()) return kResultFalse;
        if(busy.test_and_set()) {dry(d);return kResultOk;}
        struct Unlock {std::atomic_flag& flag;~Unlock(){flag.clear();}} unlock{busy};
        if(!guest) {dry(d);return kResultOk;}
        for(int c=0;c<2;++c) {
            if(d.inputs[0].silenceFlags&(1u<<c)) std::fill_n(src[c].data(),d.numSamples,0.f);
            else std::copy_n(d.inputs[0].channelBuffers32[c],d.numSamples,src[c].data());
            std::fill_n(dst[c].data(),d.numSamples,0.f);
        }
        float* a[]={src[0].data(),src[1].data()},*b[]={dst[0].data(),dst[1].data()};
        bool ok=guest->process(d,a,b);
        auto mode=std::lround(2*knobs[Listen].load());
        const auto lag=latency.load();
        const bool bypass=knobs[Bypass].load()>=0.5f;
        d.outputs[0].silenceFlags=0;
        for(int i=0;i<d.numSamples;++i) {
            for(int c=0;c<2;++c) {
                auto& ring=delay[c];
                ring[pos]=src[c][i];
                float x=src[c][i]=ring[(pos+ring.size()-lag)%ring.size()];
                float y=dst[c][i];
                if(!std::isfinite(y)) y=dst[c][i]=0;
                d.outputs[0].channelBuffers32[c][i]=(!ok || bypass || mode==1)?x:mode==2?y-x:y;
            }
            if(++pos==delay[0].size()) pos=0;
        }
        if(ok && !bypass) analyze(d.numSamples,std::pow(10.f,(knobs[Sensitivity].load()*48-24)/20.f),
                                    unsigned(std::lround(8*knobs[Bus].load())));
        else {sender.release();status=ok?0:3;}
        return kResultOk;
    }
    IPlugView* PLUGIN_API createView(FIDString) override;
};
}
#include "View.h"
using namespace timox::probe;
BEGIN_FACTORY_DEF("TimoxVasio","https://github.com/timox/SC-VST","",1)
DEF_CLASS(ProbeUid,Steinberg::PClassInfo::kManyInstances,kVstAudioEffectClass,
          "Timox SC Probe",0,"Fx|Analyzer",SCFX_VERSION,kVstVersionString,Probe::create,nullptr)
END_FACTORY
