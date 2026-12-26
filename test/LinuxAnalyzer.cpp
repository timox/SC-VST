#include "../vst3/ids.h"
#include "../analyzer/ids.h"
#include "../dsp/Preset.h"
#include "../dsp/AnalyzerBus.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace timox::scfx;

#define REQUIRE(e) do {if(!(e)){std::cerr<<"Failed line "<<__LINE__<<" "<<#e<<'\n';std::exit(1);}} while(false)
struct Module {
    void* h;
    IPtr<IPluginFactory> factory;
    Module(const char* path):h(dlopen(path,RTLD_NOW|RTLD_LOCAL)) {
        REQUIRE(h && reinterpret_cast<bool(*)(void*)>(dlsym(h,"ModuleEntry"))(h));
        factory=owned(reinterpret_cast<IPluginFactory*(*)()>(dlsym(h,"GetPluginFactory"))());
    }
    ~Module() {
        factory=nullptr;
        reinterpret_cast<bool(*)()>(dlsym(h,"ModuleExit"))();
        dlclose(h);
    }
};
struct Effect {
    IPtr<HostApplication> host=owned(new HostApplication);
    IPtr<IComponent> component;
    IPtr<IAudioProcessor> audio;
    ParameterChanges changes{17};
    float x[2][127]{},y[2][127]{};
    Effect(Module& m,FIDString id) {
        IComponent* raw=nullptr;
        REQUIRE(m.factory->createInstance(id,IComponent::iid,reinterpret_cast<void**>(&raw))==kResultOk);
        component=owned(raw);
        audio=FUnknownPtr<IAudioProcessor>(component);
        ProcessSetup setup{kRealtime,kSample32,127,48000};
        REQUIRE(component->initialize(host)==kResultOk && audio->setupProcessing(setup)==kResultOk);
        REQUIRE(component->setActive(true)==kResultOk);
        audio->setProcessing(true);
    }
    void set(ParamID id,double value) {
        int32 index,pt;
        changes.addParameterData(id,index)->addPoint(0,value,pt);
    }
    void process(bool transparent) {
        float* src[]={x[0],x[1]},*dst[]={y[0],y[1]};
        AudioBusBuffers in,out;
        in.numChannels=out.numChannels=2;
        in.channelBuffers32=src;out.channelBuffers32=dst;
        ProcessData d{};
        d.inputs=&in;d.outputs=&out;d.numSamples=127;d.numInputs=d.numOutputs=1;
        d.inputParameterChanges=&changes;
        REQUIRE(audio->process(d)==kResultOk);
        if(transparent) REQUIRE(std::memcmp(x,y,sizeof x)==0);
    }
    ~Effect() {
        audio->setProcessing(false);component->setActive(false);component->terminate();
    }
};
int main(int argc,char** argv) {
    REQUIRE(argc==3);
    Module analyzer(argv[1]),direct(argv[2]);
    Effect a(analyzer,timox::analyzer::AnalyzerUid),b(analyzer,timox::analyzer::AnalyzerUid),fx(direct,ProcessorUid);
    b.set(0,1./7);b.set(3,1./8);
    Preset preset;
    for(auto& file:std::filesystem::directory_iterator(std::filesystem::path(argv[2]).parent_path()/"../Resources/Bank")) {
        if(file.path().extension()!=".scfx") continue;
        std::ifstream f(file.path(),std::ios::binary);
        REQUIRE(preset.decode(std::string(std::istreambuf_iterator<char>(f),{})));
        if(preset.name=="Direct - Division douce") break;
    }
    REQUIRE(preset.name=="Direct - Division douce");
    preset.modulation.bus[1]=2;
    preset.modulation.routes[1]={ColorChange,200,0,0,0};
    FUnknownPtr<IConnectionPoint> connection(fx.component);
    auto msg=owned(new HostMessage);
    auto bytes=preset.encode();
    msg->setMessageID("start");msg->getAttributes()->setBinary("preset",bytes.data(),bytes.size());
    REQUIRE(connection->notify(msg)==kResultOk);
    fx.set(0,1);fx.set(1,0);
    AnalyzerBus tap;
    for(int stage=0;stage<3;++stage) {
        for(int k=0;k<400;++k) {
            if(!stage && k<40) std::this_thread::sleep_for(std::chrono::milliseconds(2));
            for(int j=0;j<127;++j) {
                double t=(127*k+j)*6.28318530718/48000;
                a.x[0][j]=a.x[1][j]=0.4f*std::sin(100*t);
                b.x[0][j]=stage==1?0.2f*std::sin(4000*t):0.5f*a.x[0][j];
                b.x[1][j]=stage==1?-b.x[0][j]:b.x[0][j];
                fx.x[0][j]=fx.x[1][j]=0.4f;
            }
            a.process(true);b.process(true);fx.process(false);
        }
        Features signal{};
        REQUIRE(tap.read(2,signal));
        std::cout<<"spectral="<<signal[ColorChange]<<" loss="<<signal[Quieter]<<" width="<<signal[Wider]
                 <<" output="<<fx.y[0][126]<<std::endl;
        REQUIRE(std::abs(signal[Quieter]-6.02/18)<0.02);
        if(stage==1) {
            REQUIRE(signal[ColorChange]>0.95 && signal[Wider]>0.99 && signal[SpectralRise]>0.8);
            REQUIRE(std::abs(fx.y[0][126]-0.1)<0.01);
        } else {
            REQUIRE(signal[ColorChange]<0.01 && signal[Wider]==0);
            REQUIRE(std::abs(fx.y[0][126]-0.4)<0.01);
        }
    }
    b.set(1,0.75); // +12 dB on the receiver signal only
    b.process(true);
    Features boosted{};
    Spectrum raw{};
    REQUIRE(tap.read(2,boosted,&raw) && boosted[Quieter]==1);
    REQUIRE(std::abs(raw.rms-0.1414)<0.01);
    b.set(2,1);b.process(true);
    Features signal{};
    REQUIRE(!tap.read(2,signal));
}
