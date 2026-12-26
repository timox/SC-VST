#pragma once
#include "../analyzer/Panel.h"
#include "EditorWindow.h"
namespace timox::probe {
class View final : public ui::Panel {
    IPtr<Probe> ctl;
    EditorWindow editor;
    bool choosing=false;
    int first=0,offset=0,drag=-1;
    std::vector<std::string> paths;
    std::string message;
    static constexpr int rows=7,slots=12;
    static std::string shorten(std::string s,size_t count) {
        if(s.size()<=count) return s;
        while(count && (s[count]&0xc0)==0x80) --count;
        return s.substr(0,count)+"…";
    }
    static std::string number(float n) {
        char buf[40];std::snprintf(buf,sizeof buf,"%.1f",n);return buf;
    }
    void button(int x,int y,int w,const std::string& name,bool active=false,int color=mint) {
        box(x,y,w,30,active?color:track);text(x+10,y+20,name,active?bg:ink);
    }
    void paint() override {
        box(0,0,width,height,bg);
        text(20,33,"SC   /   PROBE",mint);
        auto g=ctl->guest.get();
        text(158,33,g?shorten(g->name,31):"Hôte d’effet stéréo",muted);
        button(424,13,112,choosing?"Retour":"Charger",!g || choosing);
        button(544,13,102,editor.view?"Fermer":"Interface",bool(editor.view));
        button(654,13,86,"Retirer");
        if(choosing) {
            text(20,86,"EFFETS VST3   /   "+std::to_string(paths.size())+" fichiers",mint);
            button(606,65,58,"<");button(676,65,64,">");
            if(paths.empty()) text(20,150,"Aucun effet détecté. Vérifiez le dossier VST3 ou SC_PROBE_PATH.",amber);
            for(int i=0;i<slots && first+i<int(paths.size());++i) {
                box(20,108+i*40,720,36,panel);
                auto& s=paths[first+i];
                text(32,131+i*40,shorten(s,86));
            }
            text(20,620,"Cliquez uniquement sur un module de confiance. Il s’exécutera dans votre hôte.",amber);
            return;
        }
        text(20,86,"ÉCOUTE",muted);
        const char* labels[]={"Sortie","Entrée alignée","Différence"};
        int mode=int(std::lround(2*ctl->knobs[Listen].load()));
        for(int i=0;i<3;++i) button(108+i*142,66,136,labels[i],mode==i,i==2?amber:mint);
        text(548,86,std::to_string(ctl->latency.load())+" éch.",muted);
        button(650,66,90,"Bypass",ctl->knobs[Bypass]>=0.5f,amber);
        box(20,112,720,172,panel);
        text(34,137,"ENTRÉE",amber);text(120,137,"SORTIE",mint);
        text(506,137,"Écart spectral   "+number(100*ctl->meters[3])+" %",ink);
        const char* hz[]={"50","90","150","250","400","630","1k","1.6k","2.5k","4k","6.4k","11k"};
        box(34,219,690,1,track);
        for(int i=0;i<12;++i) {
            int x=39+i*58;
            for(int c=0;c<2;++c) {
                int h=int(72*std::sqrt(ctl->meters[4+12*c+i].load()));
                box(x+c*21,219-h,18,h,c?mint:amber);
            }
            text(x,240,hz[i],muted);
        }
        text(34,270,"RMS   "+number(ctl->meters[0])+" dB");
        text(246,270,"Crête / RMS   "+number(ctl->meters[1])+" dB");
        text(506,270,"Largeur   "+number(100*ctl->meters[2])+" pts");
        text(20,322,"BUS",muted);
        int bus=int(std::lround(ctl->knobs[Bus]*8));
        for(int i=0;i<=8;++i) button(72+i*48,302,43,i?std::string(1,char('A'+i-1)):"Off",i==bus);
        text(524,322,"Sensibilité",muted);
        button(610,302,32,"−");button(706,302,34,"+");
        text(647,322,std::to_string(int(std::lround(ctl->knobs[Sensitivity]*48-24)))+" dB",mint);
        text(20,372,"PARAMÈTRES   /   "+std::to_string(g?g->controls.size():0),muted);
        text(253,372,"Commande",amber);text(374,372,"Retour VST",mint);
        button(606,352,58,"<");button(676,352,64,">");
        if(!g) {
            text(36,442,ctl->savedName.empty()?"Chargez un effet VST3 pour comparer son entrée et sa sortie.":
                "Rechargez "+shorten(ctl->savedName,42)+" pour restaurer ses réglages.",mint);
            text(36,482,"Différence fait entendre la sortie moins l’entrée retardée.");
            text(36,514,"Pour piloter SC FX, choisissez un bus libre puis la même lettre dans Modulation.",muted);
        }
        for(int i=0;g && i<rows && offset+i<int(g->controls.size());++i) {
            auto& c=g->controls[offset+i];
            int y=392+30*i;
            box(20,y,720,27,panel);
            if(c.flash) box(20,y,4,27,c.fromOutput?mint:amber);
            text(32,y+19,shorten(c.name,28));
            box(288,y+10,258,6,track);
            box(288,y+10,int(258*std::clamp(c.value,0.,1.)),6,c.fromOutput?mint:amber);
            String128 value{};
            auto label=g->controller->getParamStringByValue(c.info.id,c.value,value)==kResultOk?
                       StringConvert::convert(value):number(float(c.value*100))+" %";
            text(562,y+19,shorten(label,18),(c.info.flags&ParameterInfo::kIsReadOnly)?mint:ink);
        }
        int status=ctl->status;
        text(20,629,!message.empty()?message:status==2?"Bus occupé. Choisissez une autre lettre.":
            status==3?"Traitement interrompu. Entrée alignée en écoute.":status==1?
            "Modulation active   /   Analyzer "+std::string(1,char('A'+bus-1)):"SC Probe   /   Stéréo 32 bits",
            !message.empty() || status>1?amber:muted);
    }
    void poll() override {
        if(editor.owner && editor.owner!=ctl->guest) editor.close();
        editor.poll();ctl->tick();
    }
    void closing() override {editor.close();}
    void set(ParamID id,double v) {
        ctl->beginEdit(id);ctl->setParamNormalized(id,v);ctl->knobs[id]=float(v);
        ctl->performEdit(id,v);ctl->endEdit(id);
    }
    void up() override {dragging=false;drag=-1;}
    void move(int x) override {
        auto g=ctl->guest.get();
        if(!g || drag<0 || drag>=int(g->controls.size())) return;
        auto& c=g->controls[drag];
        auto v=std::clamp((x-288)/258.,0.,1.);
        if(c.info.stepCount>0) v=std::round(v*c.info.stepCount)/c.info.stepCount;
        g->controller->setParamNormalized(c.info.id,v);g->performEdit(c.info.id,v);
    }
    void down(int x,int y) override {
        up();message.clear();
        auto g=ctl->guest.get();
        if(y>=13 && y<43 && x>=424 && x<536) {
            choosing=!choosing;
            if(choosing) {
                first=0;
                try {
                    paths=Module::getModulePaths();
                    paths.erase(std::remove_if(paths.begin(),paths.end(),[](const auto& path){
                        return path.find("Timox SC Probe.vst3")!=std::string::npos;
                    }),paths.end());
                    std::sort(paths.begin(),paths.end());
                    paths.erase(std::unique(paths.begin(),paths.end()),paths.end());
                    if(auto extra=std::getenv("SC_PROBE_PATH"); extra && *extra) {
                        paths.erase(std::remove(paths.begin(),paths.end(),extra),paths.end());
                        paths.insert(paths.begin(),extra);
                    }
                } catch(...) {paths.clear();}
            }
        } else if(choosing) {
            if(y>=65 && y<95 && x>=606) {
                if(x<664) first=std::max(0,first-slots);
                else if(first+slots<int(paths.size())) first+=slots;
            } else if(y>=108 && y<108+slots*40 && x>=20 && x<740) {
                int i=first+(y-108)/40;
                if(i>=int(paths.size())) return;
                choosing=false;editor.close();offset=0;
                try {
                    if(!ctl->replace(paths[i])) message="Chargement impossible. Choisissez un effet avec une entrée et une sortie stéréo.";
                } catch(...) {message="Erreur de chargement du module.";}
            }
        } else if(y>=13 && y<43 && x>=544 && x<646 && g) {
            if(editor.view) editor.close();
            else if(!editor.open(ctl->guest,plugFrame)) message="Interface indisponible. Utilisez les paramètres ci-dessus.";
        } else if(y>=13 && y<43 && x>=654 && x<740) {
            editor.close();ctl->replace("");offset=0;
        } else if(y>=66 && y<96) {
            if(x>=108 && x<534) set(Listen,((x-108)/142)/2.);
            if(x>=650 && x<740) set(Bypass,ctl->knobs[Bypass]<0.5f?1:0);
        } else if(y>=302 && y<332) {
            if(x>=72 && x<504) set(Bus,((x-72)/48)/8.);
            if((x>=610 && x<642) || (x>=706 && x<740))
                set(Sensitivity,std::clamp(ctl->knobs[Sensitivity].load()+(x<642?-1.:1.)/16.,0.,1.));
        } else if(g && y>=352 && y<382 && x>=606) {
            if(x<664) offset=std::max(0,offset-rows);
            else if(offset+rows<int(g->controls.size())) offset+=rows;
        } else if(g && y>=392 && y<392+30*rows && x>=280 && x<=555) {
            int i=offset+(y-392)/30;
            if(i<int(g->controls.size()) && !(g->controls[i].info.flags&ParameterInfo::kIsReadOnly)) {
                drag=i;dragging=true;move(x);
            }
        }
    }
public:
    explicit View(Probe* p):Panel(760,650),ctl(p) {}
    ~View() override {if(window) removed();}
};
inline IPlugView* PLUGIN_API Probe::createView(FIDString name) {
    return name && !std::strcmp(name,ViewType::kEditor)?new View(this):nullptr;
}
}
