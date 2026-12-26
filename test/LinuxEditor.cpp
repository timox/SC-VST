#include "../analyzer/ids.h"
#include "../vst3/ids.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "../dsp/Preset.h"
#include "../dsp/AnalyzerBus.h"
#include "public.sdk/source/common/memorystream.h"
#include <fstream>
#include <filesystem>
#include <cmath>
#include <X11/Xlib.h>
#include <dlfcn.h>
#include <chrono>
#include <thread>
#include <iostream>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace timox::scfx;

struct Frame : IPlugFrame, Linux::IRunLoop {
    Linux::ITimerHandler* timer=nullptr;
    Linux::ITimerHandler* child=nullptr;
    tresult queryInterface(const TUID id,void** out) override {
        if(FUnknownPrivate::iidEqual(id,Linux::IRunLoop::iid)) *out=static_cast<Linux::IRunLoop*>(this);
        else if(FUnknownPrivate::iidEqual(id,IPlugFrame::iid) || FUnknownPrivate::iidEqual(id,FUnknown::iid)) *out=static_cast<IPlugFrame*>(this);
        else return kNoInterface;
        return kResultOk;
    }
    uint32 addRef() override {return 1;}
    uint32 release() override {return 1;}
    tresult resizeView(IPlugView*,ViewRect*) override {return kResultOk;}
    tresult registerEventHandler(Linux::IEventHandler*,int) override {return kNotImplemented;}
    tresult unregisterEventHandler(Linux::IEventHandler*) override {return kNotImplemented;}
    tresult registerTimer(Linux::ITimerHandler* t,Linux::TimerInterval) override {if(timer) child=t;else timer=t;return kResultOk;}
    tresult unregisterTimer(Linux::ITimerHandler* t) override {if(t==child) child=nullptr;else timer=nullptr;return kResultOk;}
};
// Render actual meter data through a pair of components and the editor connection.
static bool displayAnalysis(IPluginFactory* factory,HostApplication* host,IEditController* ctl,Frame& frame) {
    IPtr<IComponent> components[2];
    FUnknownPtr<IAudioProcessor> audio[2];
    ProcessSetup setup{kRealtime,kSample32,128,48000};
    for(int i=0;i<2;++i) {
        IComponent* raw=nullptr;
        if(factory->createInstance(timox::analyzer::AnalyzerUid,IComponent::iid,reinterpret_cast<void**>(&raw))!=kResultOk) return false;
        components[i]=owned(raw);
        audio[i]=FUnknownPtr<IAudioProcessor>(raw);
        if(raw->initialize(host)!=kResultOk || audio[i]->setupProcessing(setup)!=kResultOk ||
           raw->setActive(true)!=kResultOk) return false;
        audio[i]->setProcessing(true);
    }
    FUnknownPtr<IConnectionPoint> processor(components[1]),controller(ctl);
    controller->connect(processor);processor->connect(controller);
    ParameterChanges changes(2);
    int32 q,j;
    for(ParamID id:{0,3}) changes.addParameterData(id,q)->addPoint(0,ctl->getParamNormalized(id),j);
    float l[128],r[128];
    float* src[]={l,r};
    AudioBusBuffers buffer;
    buffer.numChannels=2;buffer.channelBuffers32=src;
    ProcessData d{};
    d.inputs=d.outputs=&buffer;d.numSamples=128;d.numInputs=d.numOutputs=1;
    for(int k=0;k<200;++k) {
        for(int i=0;i<128;++i) {
            double phase=(k*128+i)*6.28318530718/48000;
            l[i]=r[i]=0.13*std::sin(150*phase)+0.05*std::sin(630*phase);
        }
        d.inputParameterChanges=nullptr;
        if(audio[0]->process(d)!=kResultOk) return false;
        for(int i=0;i<128;++i) {
            float x=0.16f*std::tanh(25.f*l[i]);
            float side=0.045f*std::sin((k*128+i)*0.52f);
            l[i]=x+side;r[i]=x-side;
        }
        d.inputParameterChanges=&changes;
        if(audio[1]->process(d)!=kResultOk) return false;
    }
    frame.timer->onTimer();
    controller->disconnect(processor);processor->disconnect(controller);
    for(int i=0;i<2;++i) {
        audio[i]->setProcessing(false);components[i]->setActive(false);components[i]->terminate();
    }
    return true;
}
static DECLARE_UID(testProbe,0x83C38E51,0xFBBE4D46,0xADEA8284,0x3F392FF1);
template<typename Click>
int checkProbe(IEditController* ctl,Frame& frame,const char* dir,Click click) {
    FUnknownPtr<IComponent> component(ctl);
    FUnknownPtr<IAudioProcessor> audio(ctl);
    ProcessSetup setup{kRealtime,kSample32,127,48000};
    if(!component || !audio || audio->setupProcessing(setup)!=kResultOk) return 20;
    auto bundle=std::filesystem::canonical(dir);
    setenv("SC_PROBE_PATH",bundle.c_str(),1);
    Preset p;
    for(auto& file:std::filesystem::directory_iterator(bundle/"Contents/Resources/Bank")) {
        if(file.path().extension()!=".scfx") continue;
        std::ifstream f(file.path(),std::ios::binary);
        if(!p.decode(std::string(std::istreambuf_iterator<char>(f),{}))) return 21;
        if(p.name=="Direct - Division douce") break;
    }
    if(p.name!="Direct - Division douce") return 22;
    p.automatic=true;p.macros[0]=1;
    auto field=[](std::string value) {
        uint32 size=value.size();
        return std::string(reinterpret_cast<char*>(&size),4)+value;
    };
    float settings[]={0,1,0.5f,0};
    std::string state="SPB1"+std::string(reinterpret_cast<char*>(settings),16)+field("Direct")+
        field("1B7CD00654FA4D429FE01798B9FD6B20")+field(field(p.encode()));
    MemoryStream stream(state.data(),state.size());
    if(component->setState(&stream)!=kResultOk || component->setActive(true)!=kResultOk) return 23;
    audio->setProcessing(true);
    click(470,25);click(270,125);
    if(audio->getLatencySamples()!=64) return 24;
    click(585,24);
    if(!frame.child) return 25;
    frame.child->onTimer();click(585,24);
    if(frame.child) return 26;
    float l[127],r[127];float* buffers[]={l,r};
    AudioBusBuffers bus;bus.numChannels=2;bus.channelBuffers32=buffers;
    ProcessData d{};d.inputs=d.outputs=&bus;d.numInputs=d.numOutputs=1;d.numSamples=127;
    AnalyzerBus tap;Features values{};
    for(int k=0;k<200;++k) {
        if(k<40) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        if(k==130) click(310,75);
        if(k==150) click(445,75);
        for(int i=0;i<127;++i) l[i]=r[i]=0.4f*std::sin((k*127+i)*0.041);
        if(audio->process(d)!=kResultOk) return 27;
        if(k>=115) for(int i=0;i<127;++i) {
            float x=0.4f*std::sin((k*127+i-64)*0.041);
            float expected=x*(k<130?0.25f:k<150?1.f:-0.75f);
            if(std::abs(l[i]-expected)>1e-4 || std::abs(r[i]-expected)>1e-4) {
                std::cerr<<k<<" expected "<<expected<<" got "<<l[i]<<std::endl;return 28;
            }
        }
    }
    if(!tap.read(8,values) || std::abs(values[Quieter]-0.669)>0.02) return 29;
    frame.timer->onTimer();
    if(std::getenv("SCFX_PREVIEW")) std::this_thread::sleep_for(std::chrono::seconds(3));
    click(700,20);
    if(audio->getLatencySamples()!=0 || tap.read(8,values)) return 30;
    audio->setProcessing(false);component->setActive(false);
    return 0;
}
int run(IPluginFactory* factory,bool analyzer,const char* direct) {
    auto display=XOpenDisplay(nullptr);
    if(!display) return 77;
    Frame frame;
    auto host=owned(new HostApplication);
    IEditController* raw=nullptr;
    if(factory->createInstance(direct?testProbe:analyzer?timox::analyzer::AnalyzerControllerUid:ControllerUid,IEditController::iid,reinterpret_cast<void**>(&raw))!=kResultOk) return 2;
    auto ctl=owned(raw);
    if(ctl->initialize(host)!=kResultOk) return 3;
    auto view=owned(ctl->createView(ViewType::kEditor));
    if(!view || view->setFrame(&frame)!=kResultOk) return 4;
    Window root=DefaultRootWindow(display);
    Window parent=XCreateSimpleWindow(display,root,0,0,960,640,0,0,0);
    XMapWindow(display,parent);XSync(display,False);
    if(view->attached(reinterpret_cast<void*>(parent),kPlatformTypeX11EmbedWindowID)!=kResultOk || !frame.timer) return 5;
    frame.timer->onTimer();
    Window r,p,*children=nullptr;
    unsigned n=0;
    if(!XQueryTree(display,parent,&r,&p,&children,&n) || n!=1) return 6;
    auto click=[&](int x,int y) {
        XEvent e{};
        e.xbutton.window=children[0];e.xbutton.button=1;e.xbutton.x=x;e.xbutton.y=y;
        for(int type:{ButtonPress,ButtonRelease}) {
            e.type=type;
            XSendEvent(display,e.xbutton.window,False,type==ButtonPress?ButtonPressMask:ButtonReleaseMask,&e);
        }
        XSync(display,False);frame.timer->onTimer();
    };
    if(direct) {
        int result=checkProbe(ctl,frame,direct,click);if(result) return result;
    } else if(analyzer) {
        click(105,90);click(200,401);
        if(ctl->getParamNormalized(0)!=1./7 || ctl->getParamNormalized(3)!=0.125) return 11;
        if(!displayAnalysis(factory,host,ctl,frame)) return 12;
    } else {
    click(100,120);
    if(ctl->getParamNormalized(1)!=0.5) return 7;
    click(573,149);
    if(ctl->getParamNormalized(1)!=0.25) return 8;
    click(480,30);click(90,200);click(665,125);click(730,245);click(375,510);click(458,580);
    if(ctl->getParamNormalized(1)!=0.25) return 9;
    }
    if(std::getenv("SCFX_PREVIEW")) std::this_thread::sleep_for(std::chrono::seconds(2));
    XFree(children);
    view->removed();view->setFrame(nullptr);view=nullptr;
    ctl->terminate();
    XDestroyWindow(display,parent);XCloseDisplay(display);
    return frame.timer?10:0;
}
int main(int argc,char** argv){
    if(argc<2 || argc>4) return 1;
    auto h=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
    if(!h || !reinterpret_cast<bool(*)(void*)>(dlsym(h,"ModuleEntry"))(h)) return 1;
    int result;
    {
        auto factory=owned(reinterpret_cast<IPluginFactory*(*)()>(dlsym(h,"GetPluginFactory"))());
        result=run(factory,argc==3,argc==4?argv[3]:nullptr);
    }
    reinterpret_cast<bool(*)()>(dlsym(h,"ModuleExit"))();
    dlclose(h);
    return result;
}
