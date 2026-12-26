#include "../analyzer/ids.h"
#include "../vst3/ids.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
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
    tresult registerTimer(Linux::ITimerHandler* t,Linux::TimerInterval) override {timer=t;return kResultOk;}
    tresult unregisterTimer(Linux::ITimerHandler*) override {timer=nullptr;return kResultOk;}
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
int run(IPluginFactory* factory,bool analyzer) {
    auto display=XOpenDisplay(nullptr);
    if(!display) return 77;
    Frame frame;
    auto host=owned(new HostApplication);
    IEditController* raw=nullptr;
    if(factory->createInstance(analyzer?timox::analyzer::AnalyzerControllerUid:ControllerUid,IEditController::iid,reinterpret_cast<void**>(&raw))!=kResultOk) return 2;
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
    if(analyzer) {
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
    if(argc!=2 && argc!=3) return 1;
    auto h=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
    if(!h || !reinterpret_cast<bool(*)(void*)>(dlsym(h,"ModuleEntry"))(h)) return 1;
    int result;
    {
        auto factory=owned(reinterpret_cast<IPluginFactory*(*)()>(dlsym(h,"GetPluginFactory"))());
        result=run(factory,argc==3);
    }
    reinterpret_cast<bool(*)()>(dlsym(h,"ModuleExit"))();
    dlclose(h);
    return result;
}
