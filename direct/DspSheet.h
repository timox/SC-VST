#pragma once
#include "MacroRanges.h"
#include "../dsp/ScDsp.h"
#include <map>
#include <cstdlib>
#include <vector>

namespace timox::scfx {
struct DspArgument {
    std::string call,name,expression,access,note,scClass;
    std::vector<std::string> controls;
};
// Analyse the displayed source without evaluating it or contacting scsynth.
inline std::string dspSheet(const std::string& code,MacroNames* units=nullptr,std::vector<std::string>* helpClasses=nullptr,std::vector<DspArgument>* rows=nullptr,bool french=true) {
    auto tr=[&](std::string_view value){return uiText(value,french);};
    // Each entry follows the positional SC class method, up to its optional mul/add.
    // A leading ! marks a structural argument fixed when the graph is created.
    static const std::map<std::string,std::string> signatures={
        {"LPF","in freq:Hz"},{"HPF","in freq:Hz"},{"BHiPass","in freq:Hz rq"},{"BHiPass4","in freq:Hz rq"},{"MixetteFaustRMS","left right thresholdDb:dB slopeBelow slopeAbove attackMs:ms releaseMs:ms"},{"BLowPass","in freq:Hz rq"},
        {"BLowPass4","in freq:Hz rq"},{"RLPF","in freq:Hz rq"},{"RHPF","in freq:Hz rq"},
        {"BPF","in freq:Hz rq"},{"BRF","in freq:Hz rq"},{"MoogFF","in freq:Hz gain reset"},
        {"BPeakEQ","in freq:Hz rq db:dB"},{"BHiShelf","in freq:Hz rs db:dB"},{"BLowShelf","in freq:Hz rs db:dB"},
        {"DelayN","in !maxdelaytime:s delaytime:s"},{"DelayC","in !maxdelaytime:s delaytime:s"},
        {"DelayL","in !maxdelaytime:s delaytime:s"},{"CombL","in !maxdelaytime:s delaytime:s decaytime:s"},
        {"AllpassC","in !maxdelaytime:s delaytime:s decaytime:s"},
        {"Limiter","in level !dur:s"},{"FreeVerb","in mix room damp"},
        {"PitchShift","in !windowSize:s pitchRatio pitchDispersion timeDispersion:s"},
        {"Compander","in control thresh slopeBelow slopeAbove clampTime:s relaxTime:s"},
        {"Amplitude","in attackTime:s releaseTime:s"},{"FreqShift","in freq:Hz phase:rad"},
        {"SinOsc","freq:Hz phase:rad"},{"Pan2","in pos level"},{"Impulse","freq:Hz phase"},
        {"Latch","in trig"},{"LeakDC","in coef"}
    };
    static const std::map<std::string,std::string> modelNotes={
#include "ScMixerModelNotes.inc"
    };
    const auto names=argumentLabels(code);
    auto clean=code;
    for (size_t i=0;i<clean.size();) {
        const auto start=i;
        if (clean.compare(i,2,"//")==0) i=clean.find('\n',i);
        else if (clean.compare(i,2,"/*")==0) {
            i=clean.find("*/",i+2);
            if (i!=clean.npos) i+=2;
        } else if (clean[i]=='"' || clean[i]=='\'') {
            const char quote=clean[i++];
            while (i<clean.size()) {
                const char ch=clean[i++];
                if (ch=='\\' && i<clean.size()) ++i;
                else if (ch==quote) break;
            }
        } else {++i; continue;}
        if (i==clean.npos) i=clean.size();
        clean.replace(start,i-start,i-start,' ');
    }
    auto ident=[](char c){return std::isalnum(static_cast<unsigned char>(c)) || c=='_';};
    std::ostringstream out;
    out<<"PARAMÈTRES DÉCLARÉS\r\n";
    for (const auto& name:names) if (!name.empty()) out<<name<<tr("   ·   réglable dans le VST\r\n");
    if (names[0].empty()) out<<tr("Aucun argument de contrôle déclaré.\r\n");
    std::map<std::string,std::vector<std::string>> dependencies;
    const auto* effect=scDspByCode(code);
    if (effect) out<<effect->notes<<"\r\n";
    for (size_t i=0;i<names.size();++i) {
        const auto& name=names[i];
        if (name.empty()) continue;
        dependencies[name]={name};
        std::string note="Argument exposé à l’hôte.";
        if (effect && i<effect->controls.size()) {
            const auto& c=effect->controls[i];
            if (units) (*units)[i]=c.unit;
            note=c.help+" / "+effect->notes;
            out<<name<<"   "<<c.help<<"\r\n";
        }
        if (rows) rows->push_back({"Fonction",name,name,"Réglable",note,{}, {name}});
    }
    auto controlsFor=[&](const std::string& expression) {
        std::vector<std::string> result;
        for (size_t pos=0;pos<expression.size();) {
            if (!ident(expression[pos])) {++pos;continue;}
            const auto start=pos++;
            while (pos<expression.size() && ident(expression[pos])) ++pos;
            const auto it=dependencies.find(expression.substr(start,pos-start));
            if (it!=dependencies.end()) for (const auto& key:it->second)
                if (std::find(result.begin(),result.end(),key)==result.end()) result.push_back(key);
        }
        return result;
    };
    bool heading=false;
    for (size_t pos=0;(pos=clean.find("var",pos))!=clean.npos;pos+=3) {
        if ((pos && ident(clean[pos-1])) || pos+3>=clean.size() ||
            !std::isspace(static_cast<unsigned char>(clean[pos+3]))) continue;
        auto begin=clean.find_first_not_of(" \t\n\r",pos+3);
        if (begin==clean.npos) break;
        auto end=clean.find_first_of(";{}",begin);
        if (end==clean.npos || clean[end]!=';') continue;
        if (!heading) {out<<tr("\r\nVARIABLES LOCALES · CALCUL\r\n");heading=true;}
        const auto eq=clean.find('=',begin);
        if (eq<end) {
            const auto expr=clean.substr(eq+1,end-eq-1);
            auto key=clean.substr(begin,eq-begin);
            key.erase(key.find_last_not_of(" \t\n\r")+1);
            if (!key.empty() && std::all_of(key.begin(),key.end(),ident)) {
                dependencies[key]=controlsFor(expr);
                if (rows) rows->push_back({"Variable locale",key,expr,"Calculé",{}, {},dependencies[key]});
            }
        }
        out<<clean.substr(begin,end-begin)<<"\r\n";
    }
    out<<tr("\r\nAPPELS ET ARGUMENTS\r\n");
    bool any=false;
    for (size_t i=0;i<clean.size();) {
        if (!std::isupper(static_cast<unsigned char>(clean[i]))) {++i;continue;}
        const auto start=i++;
        while (i<clean.size() && ident(clean[i])) ++i;
        const auto name=clean.substr(start,i-start);
        if (clean.compare(i,4,".ar(") && clean.compare(i,4,".kr(")) continue;
        if (helpClasses && std::find(helpClasses->begin(),helpClasses->end(),name)==helpClasses->end())
            helpClasses->push_back(name);
        const auto signature=signatures.find(name);
        std::vector<std::string> roles;
        if (signature!=signatures.end()) {
            std::istringstream words(signature->second);
            for (std::string word;words>>word;) roles.push_back(word);
        }
        any=true;
        out<<name<<clean.substr(i,3)<<"\r\n";
        size_t arg=i+4,index=0;
        int depth=0;
        for (size_t j=arg;j<clean.size();++j) {
            const char c=clean[j];
            if (depth==0 && (c==',' || c==')')) {
                auto expr=clean.substr(arg,j-arg);
                auto first=expr.find_first_not_of(" \t\r\n");
                if (first!=expr.npos) {
                    expr=expr.substr(first,expr.find_last_not_of(" \t\r\n")-first+1);
                    auto role=index<roles.size()?roles[index]:std::string{};
                    const auto colon=expr.find(':');
                    if (colon!=expr.npos && colon>0 && std::all_of(expr.begin(),expr.begin()+colon,ident)) {
                        const auto key=expr.substr(0,colon);
                        role=key;
                        for (auto r:roles) {
                            auto plain=r.substr(r[0]=='!');
                            if (plain.substr(0,plain.find(':'))==key) role=r;
                        }
                        expr=expr.substr(colon+1);
                        expr.erase(0,expr.find_first_not_of(" \t\r\n"));
                    }
                    const bool fixed=!role.empty() && role[0]=='!';
                    if (fixed) role.erase(0,1);
                    const bool direct=std::find(names.begin(),names.end(),expr)!=names.end() && !expr.empty();
                    const auto unitPos=role.find(':');
                    if (units && direct && unitPos!=std::string::npos) {
                        auto& unit=(*units)[std::find(names.begin(),names.end(),expr)-names.begin()];
                        const auto candidate=role.substr(unitPos+1);
                        if (unit.empty() || unit==candidate) unit=candidate; else unit="?";
                    }
                    char* end=nullptr;
                    std::strtod(expr.c_str(),&end);
                    const bool literal=!expr.empty() && end==expr.c_str()+expr.size();
                    const char* kind=fixed?"Fixe à la création":direct?"Réglable":expr=="input"?"Signal":
                        literal && !role.empty() && role!="in" && role!="control" && role!="trig"?"Constante à exposer":
                        literal?"Constante":"Expression calculée";
                    out<<"  "<<(role.empty()?"arg "+std::to_string(index+1):role)<<" = "<<expr<<"   ·   "<<tr(kind)<<"\r\n";
                    const auto ref=modelNotes.find(name+clean.substr(i,3)+" / "+role.substr(0,role.find(':')));
                    if (rows) rows->push_back({name+clean.substr(i,3),
                        role.empty()?"arg "+std::to_string(index+1):role,expr,kind,
                        ref==modelNotes.end()?std::string{}:tr("Repère SCMixer · ")+tr(ref->second),
                        name,controlsFor(expr)});
                    if (ref!=modelNotes.end()) out<<"     SCMixer · "<<tr(ref->second)<<"\r\n";
                }
                ++index;arg=j+1;
                if (c==')') break;
            } else if (c=='(' || c=='[' || c=='{') ++depth;
            else if (c==')' || c==']' || c=='}') --depth;
        }
        out<<"\r\n";
    }
    if (!any) out<<tr("Aucun appel UGen .ar(...) ou .kr(...) identifié.\r\n");
    out<<tr("Pour exposer une constante, ajoutez un argument après input, remplacez la constante par son nom et déclarez ses bornes avec // @range.");
    return out.str();
}
}
