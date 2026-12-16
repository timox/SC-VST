#pragma once
#include "Preset.h"
#include <vector>

namespace timox::scfx {
struct EffectControl {
    std::string name, unit, help;
    float normalized;
};

struct DictionaryEffect {
    std::string name, code, notes;
    std::vector<EffectControl> controls;

    Preset preset() const {
        Preset p;
        p.name=name;
        p.code=code;
        p.notes=notes;
        for (size_t i=0;i<controls.size();++i) p.macros.at(i)=controls[i].normalized;
        return p;
    }
};

// Immutable offline snapshot generated from timox/SC-DSP. Never evaluate during discovery.
inline const std::vector<DictionaryEffect>& scDspEffects() {
    static const std::vector<DictionaryEffect> effects={
#include "ScDsp.inc"
    };
    return effects;
}

inline const DictionaryEffect* scDspByName(std::string_view name) {
    for (const auto& effect:scDspEffects()) if (effect.name==name) return &effect;
    return nullptr;
}

inline const DictionaryEffect* scDspByCode(std::string code) {
    // The Windows edit control returns CRLF. Never attach stale hints to changed code.
    code.erase(std::remove(code.begin(),code.end(),'\r'),code.end());
    for (const auto& effect:scDspEffects()) if (effect.code==code) return &effect;
    return nullptr;
}
}
