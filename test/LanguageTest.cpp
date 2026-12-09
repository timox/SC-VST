#include "../vst3/Language.h"
#include "../direct/Declarations.h"
#include "../direct/DspSheet.h"
#include "../vst3/PresetNames.h"
#include <set>
#include <cstdio>
using namespace timox::scfx;
int main() {
    std::set<std::string_view> keys;
    for (const auto& entry:uiTranslations) {
        if (entry.fr.empty() || entry.en.empty() || !keys.insert(entry.fr).second ||
            uiText(entry.fr,false)!=entry.en || uiText(entry.fr,true)!=entry.fr) return 1;
    }
    if (uiText("My preset / input * gain",false)!="My preset / input * gain") return 2;
    if (uiDiagnostic("SC actif · effet en cours",false)!="SC running") return 3;
    const std::string raw="Échec de compilation :\r\nSC arrêté / Supprimer / compiler diagnostic";
    if (uiDiagnostic(raw,false)!="Compilation failed:\r\nSC arrêté / Supprimer / compiler diagnostic" || uiDiagnostic(raw,true)!=raw) return 4;
    if (validate({{"input",0,1}},false).find("reserved")==std::string::npos) return 5;
    if (dspSheet("{ |input| LPF.ar(input, 1800) }",nullptr,nullptr,nullptr,false).find("Moves the cutoff")==std::string::npos) return 6;
    try {macroRanges("@range gain 0 1",{},false);return 7;}
    catch (const std::invalid_argument& e) {if (std::string(e.what()).find("Line 1")==std::string::npos) return 8;}
    if (copyName("Café",{"Café copy"},false)!="Café copy 2") return 9;
    std::puts("Bilingual UI, validation and compiler diagnostics verified.");
}
