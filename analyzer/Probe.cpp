// Separate process for explicitly selected, trusted VST3 effects.
#include "../dsp/SoundChange.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include <iostream>
#include <sstream>
#include <map>
#include <filesystem>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace timox::scfx;
struct Guest:PlugProvider {
    using PlugProvider::PlugProvider;
    using PlugProvider::setupPlugin;
};

int main(int argc,char** argv) {
    if(argc<2) {
        std::cerr<<"sc-probe effect.vst3 [[sample:]parameterID=value ...]\n";
        return 1;
    }
    std::string error;
    auto path=std::filesystem::canonical(argv[1]).u8string();
    auto module=VST3::Hosting::Module::create(std::string(path.begin(),path.end()),error);
    if(!module) {std::cerr<<error<<'\n';return 2;}
    auto host=owned(new HostApplication);
    const auto& factory=module->getFactory();
    for(auto& info:factory.classInfos()) {
        if(info.category()!=kVstAudioEffectClass) continue;
        Guest guest(factory,info);
        if(!guest.setupPlugin(host)) return 3;
        auto ctl=guest.getControllerPtr();
        auto component=guest.getComponentPtr();
        FUnknownPtr<IAudioProcessor> audio(component);
        if(!ctl || !audio) return 4;
        std::map<ParamID,int32> flags;
        for(int i=0;i<ctl->getParameterCount();++i) {
            ParameterInfo p{};
            if(ctl->getParameterInfo(i,p)!=kResultOk) continue;
            flags[p.id]=p.flags;
            std::cerr<<p.id<<"  "<<StringConvert::convert(p.title)<<"  "<<ctl->getParamNormalized(p.id)
                     <<(p.flags&ParameterInfo::kIsReadOnly?" [read only]":"")<<'\n';
        }
        constexpr int length=96000,n=64;
        std::multimap<int,std::pair<ParamID,double>> points;
        for(int i=2;i<argc;++i) {
            std::istringstream s(argv[i]);
            ParamID id; int offset=0; double v; char c;
            if(s.str().find(':')!=std::string::npos && (!(s>>offset>>c) || c!=':')) return 5;
            if(!(s>>id>>c>>v) || c!='=' || !s.eof() || !(v>=0 && v<=1) || offset<0 || offset>=length ||
               !flags.count(id) || (flags[id]&ParameterInfo::kIsReadOnly)) {
                std::cerr<<"Invalid automation: "<<argv[i]<<'\n';return 5;
            }
            points.emplace(offset,std::make_pair(id,v));
        }
        if(component->getBusCount(kAudio,kInput)!=1 || component->getBusCount(kAudio,kOutput)!=1) return 6;
        SpeakerArrangement stereo=SpeakerArr::kStereo;
        ProcessSetup setup{kRealtime,kSample32,n,48000};
        if(audio->setBusArrangements(&stereo,1,&stereo,1)!=kResultOk ||
           audio->setupProcessing(setup)!=kResultOk) return 7;
        component->activateBus(kAudio,kInput,0,true);component->activateBus(kAudio,kOutput,0,true);
        if(component->setActive(true)!=kResultOk) return 8;
        audio->setProcessing(true);
        ParameterChanges input(ctl->getParameterCount()),output(ctl->getParameterCount());
        ProcessData data{};
        AudioBusBuffers in,out;
        std::array<std::array<float,n>,2> x{},y{};
        float* src[]={x[0].data(),x[1].data()},*dst[]={y[0].data(),y[1].data()};
        in.numChannels=out.numChannels=2;in.channelBuffers32=src;out.channelBuffers32=dst;
        data.inputs=&in;data.outputs=&out;data.numInputs=data.numOutputs=1;data.numSamples=n;
        data.inputParameterChanges=&input;data.outputParameterChanges=&output;
        SpectralMeter a,b;
        std::cout<<"type,sample,id,value\n";
        bool ok=true;
        for(int t=0;t<length;t+=n) {
            input.clearQueue();output.clearQueue();
            for(auto it=points.lower_bound(t);it!=points.lower_bound(t+n);++it) {
                auto [id,v]=it->second;
                int32 q,p;
                input.addParameterData(id,q)->addPoint(it->first-t,v,p);
                std::cout<<"in,"<<it->first<<','<<id<<','<<v<<'\n';
            }
            for(int j=0;j<n;++j) {
                double phase=(t+j)*6.28318530718/48000;
                x[0][j]=x[1][j]=float(0.25*std::sin(110*phase)+0.08*std::sin(1300*phase));
            }
            auto before=a.measure(x,48000);
            y={};in.silenceFlags=out.silenceFlags=0;
            if(audio->process(data)!=kResultOk) {ok=false;break;}
            for(int i=0;i<output.getParameterCount();++i) {
                auto q=output.getParameterData(i);
                for(int j=0;j<q->getPointCount();++j) {
                    int32 pos;double v;
                    if(q->getPoint(j,pos,v)==kResultOk)
                        std::cout<<"out,"<<t+pos<<','<<q->getParameterId()<<','<<v<<'\n';
                }
            }
            auto d=difference(before,b.measure(y,48000));
            if((t+n)%960==0)
                std::cout<<"level_dB,"<<t+n<<",,"<<d.level<<"\nspectral,"<<t+n<<",,"<<d.distance<<'\n';
        }
        audio->setProcessing(false);component->setActive(false);
        return ok?0:9;
    }
    return 10;
}
