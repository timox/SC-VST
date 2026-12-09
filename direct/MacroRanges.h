#pragma once
#include "../vst3/Language.h"
#include "../dsp/Macros.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace timox::scfx {
using MacroNames=std::array<std::string,kMacroCount>;
// Inspect only the outer function declaration. Reading a project must never execute its SC code.
// Arguments beyond the pool are still parsed so that overflow can be reported instead of truncated.
inline MacroNames argumentLabels(std::string_view code,bool* overflow=nullptr) {
    MacroNames names{};
    if (overflow) *overflow=false;
    size_t pos=0;
    auto skip=[&] {
        while (pos<code.size()) {
            if (std::isspace(static_cast<unsigned char>(code[pos]))) {++pos; continue;}
            if (code.substr(pos,2)=="//") {pos=code.find('\n',pos); continue;}
            if (code.substr(pos,2)=="/*") {
                auto end=code.find("*/",pos+2);
                pos=end==code.npos?code.size():end+2; continue;
            }
            break;
        }
    };
    skip();
    if (pos>=code.size() || code[pos++]!='{') return {};
    skip();
    if (pos>=code.size()) return {};
    const bool bars=code[pos]=='|';
    if (bars) ++pos;
    else if (code.substr(pos,3)=="arg" && pos+3<code.size() &&
             std::isspace(static_cast<unsigned char>(code[pos+3]))) pos+=3;
    else return {};
    for (unsigned index=0;; ++index) {
        skip();
        const auto start=pos;
        if (pos>=code.size() || !std::isalpha(static_cast<unsigned char>(code[pos]))) return {};
        while (pos<code.size() && (std::isalnum(static_cast<unsigned char>(code[pos])) || code[pos]=='_')) ++pos;
        if (index && index<=names.size()) names[index-1]=std::string(code.substr(start,pos-start));
        else if (index && overflow) *overflow=true;
        skip();
        if (pos<code.size() && code[pos]=='=') {
            int depth=0;
            char quote=0;
            while (++pos<code.size()) {
                const char ch=code[pos];
                if (quote) {
                    if (ch=='\\' && pos+1<code.size()) ++pos;
                    else if (ch==quote) quote=0;
                } else if (ch=='"' || ch=='\'') quote=ch;
                else if (ch=='(' || ch=='[' || ch=='{') ++depth;
                else if (ch==')' || ch==']' || ch=='}') --depth;
                else if (!depth && (ch==',' || ch==(bars?'|':';'))) break;
            }
        }
        if (pos>=code.size()) return {};
        if (code[pos]==(bars?'|':';')) break;
        if (code[pos++]!=',') return {};
    }
    return names;
}

using MacroRanges=std::array<std::array<float,2>,kMacroCount>;
inline MacroRanges macroRanges(const std::string& code,const MacroNames& names,bool french=true) {
    auto tr=[&](std::string_view value){return uiText(value,french);};
    bool overflow=false;
    argumentLabels(code,&overflow);
    if (overflow)
        throw std::invalid_argument("Trop d'arguments : "+std::to_string(kMacroCount)+" au maximum après input.");
    MacroRanges ranges{};
    std::array<bool,kMacroCount> specified{};
    for (auto& range:ranges) range={0.f,1.f};
    std::istringstream lines(code);
    std::string line;
    unsigned lineNumber=0;
    while (std::getline(lines,line)) {
        ++lineNumber;
        const auto start=line.find_first_not_of(" \t\r");
        if (start!=line.npos && line.compare(start,6,"@range")==0)
            throw std::invalid_argument(tr("Ligne ")+std::to_string(lineNumber)+tr(" : écrivez // @range au début de la ligne."));
        if (start==line.npos || line.compare(start,2,"//")) continue;
        std::istringstream fields(line.substr(start+2));
        fields.imbue(std::locale::classic());
        std::string tag,name,extra;
        fields>>tag;
        if (tag!="@range") continue;
        float low=0,high=0;
        if (!(fields>>name>>low>>high) || fields>>extra || !std::isfinite(low) ||
            !std::isfinite(high) || low>=high)
            throw std::invalid_argument(tr("Ligne ")+std::to_string(lineNumber)+tr(" : Bornes invalides. Exemple : // @range diviseur 1 4"));
        const auto found=std::find(names.begin(),names.end(),name);
        if (found==names.end()) throw std::invalid_argument(tr("Ligne ")+std::to_string(lineNumber)+tr(" : Variable non declaree : ")+name);
        const auto i=found-names.begin();
        if (specified[i]) throw std::invalid_argument(tr("Ligne ")+std::to_string(lineNumber)+tr(" : Bornes en double : ")+name);
        specified[i]=true;
        ranges[i]={low,high};
    }
    return ranges;
}
}
