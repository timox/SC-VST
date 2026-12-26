#include "../vst3/ids.h"
#include "../dsp/Preset.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <cmath>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace timox::scfx;

int test(IPluginFactory* factory,const std::filesystem::path& bank) {
    IComponent* raw=nullptr;
    if(factory->createInstance(ProcessorUid,IComponent::iid,reinterpret_cast<void**>(&raw))!=kResultOk) return 2;
    auto host=owned(new HostApplication);
    auto component=owned(raw);
    FUnknownPtr<IAudioProcessor> audio(component);
    FUnknownPtr<IConnectionPoint> connection(component);
    ProcessSetup setup{kRealtime,kSample32,127,48000.};
    if(!audio || !connection || component->initialize(host)!=kResultOk ||
       audio->setupProcessing(setup)!=kResultOk || component->setActive(true)!=kResultOk) return 3;
    audio->setProcessing(true);
    float left[127],right[127];
    float* channels[]={left,right};
    AudioBusBuffers bus{};
    bus.numChannels=2;bus.channelBuffers32=channels;
    ProcessData data{};
    data.numInputs=data.numOutputs=1;data.inputs=data.outputs=&bus;data.numSamples=127;
    int count=0;
    for(;;++count) {
        std::ifstream file(bank/(std::to_string(count)+".scfx"),std::ios::binary);
        if(!file) break;
        Preset preset;
        if(!preset.decode(std::string(std::istreambuf_iterator<char>(file),{}))) return 4;
        std::cout<<preset.name<<std::endl;
        // Test a real dry/wet modulation after the first preset has settled.
        auto load=[&] (const char* command) {
            auto msg=owned(new HostMessage);
            const auto bytes=preset.encode();
            msg->setMessageID(command);
            msg->getAttributes()->setBinary("preset",bytes.data(),bytes.size());
            return connection->notify(msg);
        };
        if(load("start")!=kResultOk) return 5;
        ParameterChanges automation(17);
        int32 q=0,pt=0;
        for(unsigned id=0;id<17;++id)
            automation.addParameterData(id,q)->addPoint(0,id?preset.macros[id-1]:1.,pt);
        data.inputParameterChanges=&automation;
        double diff=0,power=0;
        for(int block=0;block<600;++block) {
            if(block<30) std::this_thread::sleep_for(std::chrono::milliseconds(2));
            if(!count && block==500) {
                preset.modulation.routes[0]={Sequence,0,0,0,0};
                preset.modulation.steps.fill(4);
                if(load("settings")!=kResultOk) return 6;
            }
            for(int i=0;i<127;++i) left[i]=right[i]=0.22f*std::sin((block*127+i)*0.041);
            if(audio->process(data)!=kResultOk) return 7;
            for(int i=0;i<127;++i) {
                if(!std::isfinite(left[i]) || !std::isfinite(right[i])) return 8;
                if(block<55) continue;
                float dry=0.22f*std::sin((block*127+i-64)*0.041);
                if(!count && block>510 && std::abs(left[i]-dry)>0.00001f) return 9;
                diff+=std::abs(left[i]-dry); power+=std::abs(left[i]);
            }
        }
        if(count<24 && (diff<0.1 || power<0.1)) return 10;
    }
    audio->setProcessing(false);component->setActive(false);component->terminate();
    return count<24?11:0;
}
int main(int argc,char** argv){
    if(argc!=2) return 1;
    auto h=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
    if(!h) {std::cerr<<dlerror();return 1;}
    if(!reinterpret_cast<bool(*)(void*)>(dlsym(h,"ModuleEntry"))(h)) return 1;
    int result;
    {
        auto factory=owned(reinterpret_cast<IPluginFactory*(*)()>(dlsym(h,"GetPluginFactory"))());
        result=test(factory,std::filesystem::path(argv[1]).parent_path()/"../Resources/Bank");
    }
    reinterpret_cast<bool(*)()>(dlsym(h,"ModuleExit"))();
    dlclose(h);
    return result;
}
