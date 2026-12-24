#include "../direct/DspSheet.h"
#include <set>
using namespace timox::scfx;
int main() {
    std::set<std::string> names;
    for (const auto& fx:scDspEffects()) {
        auto p=fx.preset();
        if (!names.insert(p.name).second || scDspByName(p.name)!=&fx) return 1;
        Preset roundTrip;
        if (!roundTrip.decode(p.encode()) || roundTrip.encode()!=p.encode()) return 2;
        auto labels=argumentLabels(p.code);
        auto ranges=macroRanges(p.code,labels);
        MacroNames units{};
        std::vector<DspArgument> rows;
        auto sheet=dspSheet(p.code,&units,nullptr,&rows);
        if (sheet.find(fx.notes)==sheet.npos || rows.size()<fx.controls.size()) return 3;
        for (size_t i=0;i<fx.controls.size();++i) {
            const auto& c=fx.controls[i];
            if (labels[i]!=c.name || c.unit!=units[i] || rows[i].note.find(c.help)==sheet.npos ||
                ranges[i][0]>=ranges[i][1] || p.macros[i]!=c.normalized) return 4;
        }
        if (scDspByCode(p.code+" // edit") || scDspByCode(p.code+"\r")!=&fx) return 5;
    }
    return names.size()==41 ? 0 : 6;
}
