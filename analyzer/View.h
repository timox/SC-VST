#pragma once
#include "Panel.h"
namespace timox::analyzer {
class View final:public ui::Panel {
    IPtr<AnalyzerController> ctl;
    Features levels{};
    void paint() {
        const int selected=int(std::lround(ctl->getParamNormalized(busId)*7));
        const auto gain=ctl->getParamNormalized(gainId);
        const auto status=ctl->reading.status;
        box(0,0,width,height,bg);
        text(20,30,"SC   /   ANALYZER",mint);
        const bool bypass=ctl->getParamNormalized(bypassId)>=0.5;
        box(396,11,104,28,bypass?amber:track);
        text(418,30,bypass?"BYPASS":"ACTIVE",bypass?bg:ink);
        text(20,61,"BUS",muted);
        text(110,61,bypass?"Bypass":status==1?"Signal de controle actif":status==2?
             "Bus occupe - choisir une autre lettre":status==3?"Memoire indisponible":"En attente du signal",
             status>1?amber:muted);
        for(int i=0;i<8;++i) {
            box(20+61*i,74,53,35,i==selected?mint:track);
            text(42+61*i,97,std::string(1,char('A'+i)),i==selected?bg:ink);
        }
        box(20,126,480,211,panel);
        const char* labels[]={"","Enveloppe","Graves","Mediums","Aigus","Attaques","Hauteur","Brillance"};
        for(unsigned i=1;i<=7;++i) {
            int y=123+27*i;
            text(34,y+4,labels[i]);
            box(146,y-6,280,8,track);
            box(146,y-6,int(280*levels[i]),8,i==5?amber:mint);
            text(442,y+4,std::to_string(int(levels[i]*100+0.5f))+"%",muted);
        }
        text(20,369,"Sensibilite");
        box(146,360,280,5,track);box(146,360,int(280*gain),5,mint);
        box(145+int(280*gain),354,3,17,amber);
        text(440,369,std::to_string(int(std::lround(gain*48-24)))+" dB",mint);
        const int ref=int(std::lround(ctl->getParamNormalized(referenceId)*8));
        text(20,409,"Avant / ref.",muted);
        for(int i=0;i<=8;++i) {
            box(142+i*40,389,37,29,i==ref?amber:track);
            text(142+i*40+(i?13:5),409,i?std::string(1,char('A'+i-1)):"Off",i==ref?bg:ink);
        }
        box(20,432,480,173,panel);
        if(!ref || ref==selected+1 || !ctl->reading.compared || bypass) {
            text(34,468,"COMPARAISON  /  AVANT ET APRES",mint);
            text(34,502,"1   Avant l'effet, placer un Analyzer sur A.");
            text(34,530,"2   Apres l'effet, choisir le bus B et la reference A.");
            text(34,574,!ref?"Comparaison desactivee":ref==selected+1?
                 "La reference doit utiliser un autre bus.":"En attente de la reference",amber);
            return;
        }
        const auto& d=ctl->reading.change;
        char line[128];
        std::snprintf(line,sizeof line,"%c vers %c    /    Ecart spectral %.1f %%", 'A'+ref-1,'A'+selected,100*d.distance);
        text(34,456,line,mint);
        const char* labelsHz[]={"50","90","150","250","400","630","1k","1.6k","2.5k","4k","6.4k","11k"};
        box(31,506,456,1,muted);
        for(int i=0;i<12;++i) {
            int h=int(std::lround(38*std::sqrt(std::abs(d.shift[i]))));
            box(35+38*i,d.shift[i]>0?506-h:507,26,h,d.shift[i]>0?mint:amber);
            text(33+38*i,562,labelsHz[i],muted);
        }
        std::snprintf(line,sizeof line,"RMS %+.1f dB     Crete/RMS %+.1f dB     Largeur %+.0f pts",
                      d.level,d.crest,100*d.width);
        text(34,592,line);
    }
    void poll() {
        ctl->sendMessageID("read");
        for(unsigned i=1;i<=7;++i) {
            float v=ctl->reading.values[i];
            levels[i]=std::max(levels[i]*0.79f,v>=0 && v<=1?v:0.f);
        }
    }
    void set(ParamID id,double value) {
        ctl->setParamNormalized(id,value);ctl->performEdit(id,value);
    }
    void move(int x) {if(dragging) set(gainId,std::clamp((x-146)/280.,0.,1.));}
    void up() {if(dragging) ctl->endEdit(gainId);dragging=false;}
    void down(int x,int y) {
        up();
        if(y>=389 && y<418 && x>=142 && x<502) {
            ctl->beginEdit(referenceId);set(referenceId,((x-142)/40)/8.);ctl->endEdit(referenceId);
        } else if(x>=20 && x<500 && y>=74 && y<109) {
            ctl->beginEdit(busId);set(busId,((x-20)/61)/7.);ctl->endEdit(busId);
        } else if(y>=345 && y<382 && x>=135 && x<=436) {
            dragging=true;ctl->beginEdit(gainId);move(x);
        } else if(y>=11 && y<39 && x>=396 && x<500) {
            ctl->beginEdit(bypassId);set(bypassId,ctl->getParamNormalized(bypassId)<0.5?1:0);ctl->endEdit(bypassId);
        }
    }
public:
    explicit View(AnalyzerController* c):Panel(520,626),ctl(c) {}
    ~View() override {if(window) removed();}
};
inline IPlugView* PLUGIN_API AnalyzerController::createView(FIDString name) {
    return name && !std::strcmp(name,ViewType::kEditor)?new View(this):nullptr;
}
}
