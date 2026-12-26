#pragma once
#include <cstdint>
#include "Modulation.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <string_view>

namespace timox::scfx {
struct Preset {
    std::string name = "Stereo delay";
    std::string code = "{ |input| DelayN.ar(input, 0.25, [0.12, 0.185]) * 0.7 }";
    std::string notes;
    bool automatic = false;
    std::array<float,kMacroCount> macros{};
    float wet = 1.f;
    Modulation modulation;
    static constexpr size_t limit = 131072;
    std::string encode() const {
        std::string bytes = "SCF1";
        bytes.push_back(automatic);
        bytes.append(reinterpret_cast<const char*>(&wet), sizeof wet);
        for (auto* field : {&name,&code,&notes}) {
            uint32_t length = static_cast<uint32_t>(field->size());
            bytes.append(reinterpret_cast<const char*>(&length), sizeof length);
            bytes += *field;
        }
        // Preserve the exact old format when no modulation settings were edited.
        const Modulation defaults;
        if (std::memcmp(&modulation,&defaults,sizeof modulation)!=0) {
            const bool linked=modulation.bus!=defaults.bus;
            bytes+=linked?"MOD2":"MOD1";
            bytes.append(reinterpret_cast<const char*>(&modulation),linked?sizeof modulation:legacyModBytes);
        }
        // MAC1 keeps presets that only use the first four macros readable by older releases.
        const auto used=[&](auto first){return std::any_of(first,macros.end(),[](float v){return v!=0.f;});};
        if (used(macros.begin()+kLegacyMacroCount)) {
            bytes+="MAC2";
            const uint32_t count=kMacroCount;
            bytes.append(reinterpret_cast<const char*>(&count),sizeof count);
            bytes.append(reinterpret_cast<const char*>(macros.data()),sizeof macros);
        } else if (used(macros.begin())) {
            bytes+="MAC1";
            bytes.append(reinterpret_cast<const char*>(macros.data()),kLegacyMacroCount*sizeof(float));
        }
        return bytes;
    }
    bool decode(std::string_view bytes) {
        if (bytes.size()<9 || bytes.size()>limit || bytes.substr(0,4)!="SCF1") return false;
        Preset p;
        p.automatic = bytes[4]!=0;
        std::memcpy(&p.wet,bytes.data()+5,4);
        if (!(p.wet>=0 && p.wet<=1)) return false;
        bytes.remove_prefix(9);
        for (auto* field : {&p.name,&p.code,&p.notes}) {
            if (bytes.size()<4) return false;
            uint32_t length;
            std::memcpy(&length,bytes.data(),4);
            bytes.remove_prefix(4);
            if (length>bytes.size()) return false;
            field->assign(bytes.substr(0,length));
            bytes.remove_prefix(length);
            if (field->find('\0')!=std::string::npos) return false;
        }
        if (bytes.substr(0,4)=="MOD1" || bytes.substr(0,4)=="MOD2") {
            const auto n=bytes[3]=='2'?sizeof p.modulation:legacyModBytes;
            bytes.remove_prefix(4);
            if (bytes.size()<n) return false;
            std::memcpy(&p.modulation,bytes.data(),n);
            if (!p.modulation.valid()) return false;
            bytes.remove_prefix(n);
        }
        if (!bytes.empty()) {
            if (bytes.size()<4) return false;
            const auto tag=bytes.substr(0,4);
            bytes.remove_prefix(4);
            uint32_t count=0;
            if (tag=="MAC1") count=kLegacyMacroCount;
            else if (tag=="MAC2" && bytes.size()>=4) {
                std::memcpy(&count,bytes.data(),4);
                bytes.remove_prefix(4);
                if (!count || count>4096) return false;
            } else return false;
            if (bytes.size()!=count*sizeof(float)) return false;
            // A future, larger pool loses only the macros this build cannot expose.
            for (uint32_t i=0;i<count;++i) {
                float v;
                std::memcpy(&v,bytes.data()+i*sizeof(float),sizeof v);
                if (!(v>=0 && v<=1)) return false;
                if (i<kMacroCount) p.macros[i]=v;
            }
        }
        *this=std::move(p);
        return true;
    }
};
}
