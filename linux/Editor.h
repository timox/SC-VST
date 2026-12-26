#pragma once
#include "../dsp/AnalyzerBus.h"
#include "Bank.h"
#include "../vst3/state.h"
#include "public.sdk/source/common/pluginview.h"
#include "pluginterfaces/base/ustring.h"
#include <cairo/cairo-xlib.h>
#include <X11/Xatom.h>
#include <sstream>
#include <iomanip>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;
namespace timox::scfx {
namespace {
// All X11 and controller calls stay on the host's UI run loop.
class Editor final : public CPluginView, public Linux::ITimerHandler {
    IPtr<Controller> ctl;
    AnalyzerBus monitor;
    FUnknownPtr<Linux::IRunLoop> loop;
    Display* display=nullptr;
    Window window=0;
    cairo_surface_t* surface=nullptr;
    cairo_t* dc=nullptr;
    bool differences=false;
    int first=0, selected=0, drag=-1, ticks=0;
    bool modulation=false;
    static constexpr int width=960,height=640,rows=16;
    static constexpr int bg=0x10151e,card=0x192331,track=0x344356,ink=0xeaf0f6,
                         muted=0xa3b6c8,mint=0x65e3c2,amber=0xffbc75,focus=0x204844;
    static constexpr const char* names[]={"Aucune","Enveloppe","Graves","Médiums","Aigus","Attaques",
        "Hauteur","Brillance","LFO sinus","Séquence","Aléatoire",
        "Écart spectral","Gain +","Perte","Plus large","Plus étroit","Crêtes +","Crêtes −","Aigus ajoutés"};
    void color(int c) {
        cairo_set_source_rgb(dc,((c>>16)&255)/255.,((c>>8)&255)/255.,(c&255)/255.);
    }
    void box(int x,int y,int w,int h,int c) {
        color(c);cairo_rectangle(dc,x,y,w,h);cairo_fill(dc);
    }
    void text(int x,int y,const std::string& str,int c=ink,int size=14,int limit=920) {
        cairo_save(dc);
        cairo_rectangle(dc,x,y-size-3,limit,size+9);cairo_clip(dc);
        color(c);cairo_set_font_size(dc,size);cairo_move_to(dc,x,y);
        cairo_show_text(dc,str.c_str());cairo_restore(dc);
    }
    void button(int x,int y,int w,const std::string& label,bool on=false) {
        box(x,y,w,30,on?mint:track);text(x+10,y+20,label,on?bg:ink,13,w-14);
    }
    void bar(int x,int y,int w,double base,double mod) {
        box(x,y,w,5,track);box(x,y,int(w*std::clamp(mod,0.,1.)),5,mint);
        box(x+int(w*std::clamp(base,0.,1.))-1,y-4,3,13,amber);
    }
    int count() const {
        int n=0;while(n<int(kMacroCount) && !ctl->macroNames[n].empty()) ++n;return n;
    }
    std::string title(int id) const {return id?ctl->macroTitle(id-1):"Dry/Wet";}
    double live(int id) const {
        return ctl->preset.modulation.routes[id].source && ctl->status.find("SC actif")!=std::string::npos
            ?ctl->levels[id]:ctl->getParamNormalized(id);
    }
    void draw() {
        if(!surface) return;
        auto& m=ctl->preset.modulation;
        if(selected>count()) selected=0;
        dc=cairo_create(surface);
        cairo_push_group(dc);
        cairo_select_font_face(dc,"DejaVu Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
        box(0,0,width,height,bg);
        text(22,35,"SC  /  DIRECT",mint,19);
        text(180,34,"LINUX    ·    VST3",muted,12);
        button(322,14,104,"Principal",!modulation);
        button(434,14,124,"Modulation",modulation);
        button(762,14,90,"Démarrer");button(860,14,78,"Arrêter");
        box(18,62,282,543,card);box(320,62,622,543,card);
        const auto& bank=linuxBank();
        if(!modulation) {
            text(32,90,"PRESETS    /    "+std::to_string(bank.size()),mint,13);
            button(210,69,34,"−");button(250,69,34,"+");
            for(int j=0;j<rows && first+j<int(bank.size());++j) {
                const auto& p=bank[first+j].preset;
                int y=106+30*j;
                bool on=ctl->preset.name==p.name;
                if(on) {box(22,y,274,29,focus);box(22,y,3,29,mint);}
                text(34,y+19,p.name,on?mint:ink,13,254);
            }
            text(340,92,ctl->preset.name,ink,19,570);
            for(int i=0;i<=count();++i) {
                int y=122+i*27;
                text(340,y+4,title(i),i?ink:mint,14,148);
                bar(498,y-3,300,ctl->getParamNormalized(i),live(i));
                std::ostringstream s;
                if(i) s<<std::setprecision(4)<<ctl->normalizedParamToPlain(i,live(i));
                else s<<int(live(i)*100+0.5)<<" %";
                text(822,y+4,s.str(),mint,14,110);
            }
            if(count()<15) text(340,573,ctl->preset.notes,muted,13,575);
        } else {
            text(33,90,"CIBLES    /    VALEUR ACTIVE",mint,13);
            for(int i=0;i<=count();++i) {
                int y=106+i*28;
                if(selected==i) {box(22,y,274,27,focus);box(22,y,3,27,mint);}
                text(32,y+18,title(i),ink,13,132);
                bar(171,y+11,111,ctl->getParamNormalized(i),live(i));
            }
            auto r=m.routes[selected];
            text(340,92,title(selected),ink,19,360);
            text(736,92,"Base",amber,13);text(810,92,"Modulée",mint,13);
            for(int i=0;i<(differences?SourceCount-ColorChange:int(ColorChange));++i) {
                int s=i+(differences?ColorChange:0);
                button(340+i%4*146,112+i/4*36,138,names[s],r.source==s);
            }
            button(778,184,138,differences?"← Mesures":"Écarts →",differences);
            if(differences) text(344,204,"Exemple   /   Avant A, après B avec référence A",muted,13);
            auto slider=[&](int y,const char* label,double pos,const std::string& value){
                text(340,y+4,label);bar(498,y-3,300,pos,pos);text(822,y+4,value,mint);
            };
            slider(247,"Profondeur",r.depth/200.,std::to_string(int(r.depth)-100)+" %");
            slider(284,"Attaque",r.attack/100.,std::to_string(r.attack)+" ms");
            slider(321,"Relâchement",r.release/200.,std::to_string(5*r.release)+" ms");
            slider(358,"BPM de secours",(m.bpm-40)/200.,std::to_string(m.bpm));
            text(340,404,"Cycle en temps");
            const char* lengths[]={"4","2","1","1/2","1/4"};
            for(int i=0;i<5;++i) button(498+84*i,384,76,lengths[i],int(r.rate)==i);
            text(340,454,"SÉQUENCE PARTAGÉE   /   16 PAS",mint,13);
            for(int i=0;i<16;++i) {
                int x=340+36*i;
                box(x,472,32,65,track);
                box(x,537-m.steps[i]*16,32,m.steps[i]*16,mint);
                text(x+6,558,std::to_string(i+1),i%4?muted:ink,12);
            }
            auto bus=m.bus[selected];
            button(340,565,94,"Locale",!bus);
            for(unsigned k=1;k<=analyzerCount;++k)
                button(440+int(k-1)*60,565,54,std::string(1,char('A'+k-1)),bus==k);
            Features signal{};
            if(bus) text(34,597,std::string("Analyzer ")+char('A'+bus-1)+((r.source>=Sine && r.source<ColorChange)?
                "   /   tempo local":monitor.read(bus,signal)?"   /   connecté":"   /   en attente"),mint,13);
            else text(34,597,"Source locale ou bus Analyzer A à H",muted,13);
        }
        auto msg=ctl->status;
        std::replace(msg.begin(),msg.end(),'\n',' ');
        text(22,627,msg.empty()?"Sélectionnez un preset pour démarrer.":msg,muted,13,915);
        cairo_pop_group_to_source(dc);cairo_paint(dc);
        cairo_destroy(dc);cairo_surface_flush(surface);XFlush(display);
    }
    void endDrag() {
        if(drag>=0 && drag<=int(kMacroCount)) ctl->endEdit(drag);
        drag=-1;
    }
    void move(int x,int y) {
        const double v=std::clamp((x-498)/300.,0.,1.);
        if(drag<0) return;
        if(drag<=int(kMacroCount)) {
            ctl->setParamNormalized(drag,v);ctl->performEdit(drag,v);
            if(drag) ctl->preset.macros[drag-1]=float(v); else ctl->preset.wet=float(v);
            return;
        }
        auto& m=ctl->preset.modulation;
        auto& r=m.routes[selected];
        if(drag==20) r.depth=std::lround(200*v);
        if(drag==21) r.attack=std::lround(100*v);
        if(drag==22) r.release=std::lround(200*v);
        if(drag==23) m.bpm=40+std::lround(200*v);
        if(drag==24 && x>=340 && x<916) m.steps[(x-340)/36]=std::clamp((545-y)/16,0,4);
        ctl->command("settings");
    }
    void press(int x,int y,int key) {
        endDrag();
        const auto& bank=linuxBank();
        if(!modulation && x<300 && (key==4 || key==5 || (y>=69 && y<99 && x>=210))) {
            int delta=key==4?-3:key==5?3:x<250?-rows:rows;
            first=std::clamp(first+delta,0,std::max(0,int(bank.size())-rows));return;
        }
        if(key!=1) return;
        if(y>=14 && y<44) {
            if(x>=322 && x<558) modulation=x>=434;
            if((x>=762 && x<852) || (x>=860 && x<938)) {
                ctl->preset.automatic=x<852;
                if(x>=860) {ctl->command("settings");ctl->command("stop");}
                else ctl->command("start");
            }
            return;
        }
        if(x>=18 && x<300 && y>=106) {
            if(modulation) {
                if((y-106)/28<=count()) selected=(y-106)/28;
                differences=ctl->preset.modulation.routes[selected].source>=ColorChange;
            } else if((y-106)/30<rows && first+(y-106)/30<int(bank.size())) {
                ctl->preset=bank[first+(y-106)/30].preset;
                ctl->preset.automatic=true;
                ctl->updateMacroNames();
                for(unsigned i=0;i<targetCount;++i) {
                    const float v=i?ctl->preset.macros[i-1]:ctl->preset.wet;
                    ctl->beginEdit(i);ctl->setParamNormalized(i,v);ctl->performEdit(i,v);ctl->endEdit(i);
                }
                selected=count()?1:0;ctl->command("start");
            }
            return;
        }
        if(!modulation) {
            if(x>=486 && x<=810 && y>=109 && (y-109)/27<=count()) {
                drag=(y-109)/27;ctl->beginEdit(drag);move(x,y);
            }
            return;
        }
        auto& r=ctl->preset.modulation.routes[selected];
        if(x>=340 && x<920 && y>=565 && y<595) {
            auto& bus=ctl->preset.modulation.bus[selected];
            bus=x<440?0:1+(x-440)/60;
            if(bus && (r.source==Off || (r.source>=Sine && r.source<ColorChange))) r.source=Envelope;
            if(!bus && r.source>=ColorChange) {r.source=Envelope;differences=false;}
        } else if(x>=340 && x<924 && y>=112 && y<220) {
            const int s=(y-112)/36*4+(x-340)/146;
            if(s==11) {differences=!differences;return;}
            if(differences && s>=8) return;
            r.source=s+(differences?ColorChange:0);
            auto& bus=ctl->preset.modulation.bus[selected];
            if(differences && !bus) bus=2;
        } else if(y>=384 && y<414 && x>=498 && x<918) r.rate=(x-498)/84;
        else if(y>=229 && y<377 && x>=486 && x<=810) drag=20+(y-229)/37;
        else if(y>=472 && y<=537 && x>=340 && x<916) drag=24;
        else return;
        if(drag>=0) move(x,y);else ctl->command("settings");
    }
public:
    explicit Editor(Controller* c):ctl(c) {rect={0,0,width,height};}
    OBJ_METHODS(Editor,CPluginView)
    DEFINE_INTERFACES
        DEF_INTERFACE(Linux::ITimerHandler)
    END_DEFINE_INTERFACES(CPluginView)
    REFCOUNT_METHODS(CPluginView)
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
        return type && !std::strcmp(type,kPlatformTypeX11EmbedWindowID)?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent,FIDString type) override {
        if(display || !parent || isPlatformTypeSupported(type)!=kResultTrue) return kResultFalse;
        loop=FUnknownPtr<Linux::IRunLoop>(plugFrame);
        if(!loop || !(display=XOpenDisplay(nullptr))) return kResultFalse;
        window=XCreateSimpleWindow(display,reinterpret_cast<Window>(parent),0,0,width,height,0,0,bg);
        XSelectInput(display,window,ExposureMask|ButtonPressMask|ButtonReleaseMask|Button1MotionMask);
        unsigned long info[]={0,1};
        auto atom=XInternAtom(display,"_XEMBED_INFO",False);
        XChangeProperty(display,window,atom,atom,32,PropModeReplace,reinterpret_cast<unsigned char*>(info),2);
        surface=cairo_xlib_surface_create(display,window,DefaultVisual(display,DefaultScreen(display)),width,height);
        XMapWindow(display,window);XFlush(display);
        if(loop->registerTimer(this,40)!=kResultOk) {loop=nullptr;removed();return kResultFalse;}
        return CPluginView::attached(parent,type);
    }
    void PLUGIN_API onTimer() override {
        if(!display) return;
        while(XPending(display)) {
            XEvent e;XNextEvent(display,&e);
            if(e.type==ButtonPress) press(e.xbutton.x,e.xbutton.y,e.xbutton.button);
            if(e.type==MotionNotify) move(e.xmotion.x,e.xmotion.y);
            if(e.type==ButtonRelease) endDrag();
        }
        if(ticks++%12==0) ctl->command("status");
        ctl->sendMessageID("mod-levels");
        draw();
    }
    tresult PLUGIN_API removed() override {
        endDrag();
        if(loop && display) loop->unregisterTimer(this);
        loop=nullptr;
        if(surface) cairo_surface_destroy(surface);
        if(display) {XDestroyWindow(display,window);XCloseDisplay(display);}
        surface=nullptr;display=nullptr;
        return CPluginView::removed();
    }
    ~Editor() override {if(display) removed();}
};
}
