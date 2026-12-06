#include "../dsp/Preset.h"
#include "../direct/MacroRanges.h"
#include <cstring>
int main() {
    const std::string source="// @range diviseur 1 4\n{ |input, diviseur| input / diviseur }";
    const auto names=timox::scfx::argumentLabels(source);
    if (timox::scfx::macroRanges(source,names)[0]!=std::array<float,2>{1,4}) return 6;
    for (auto bad:{"1 1","5 0","nan 4","1 inf","1 4 extra"}) {
        try {timox::scfx::macroRanges(std::string("// @range diviseur ")+bad,names); return 7;}
        catch (const std::invalid_argument&) {}
    }
    timox::scfx::Preset a,b;
    a.notes="line one\nline two"; a.automatic=true; a.wet=0.25f;
    const auto bytes=a.encode();
    if (!b.decode(bytes) || b.encode()!=bytes) return 1;
    for (size_t i=0;i<bytes.size();++i)
        if (b.decode(bytes.substr(0,i)) || b.encode()!=bytes) return 2;
    if (b.decode(bytes+"x")) return 3;
    a.macros={0.1f,0.2f,0.3f,1.f};
    // Only the first four macros are used: keep the MAC1 block older releases can read.
    const auto legacy=a.encode();
    if (legacy.find("MAC1")==legacy.npos || legacy.find("MAC2")!=legacy.npos) return 8;
    if (!b.decode(legacy) || b.macros!=a.macros) return 4;
    if (!b.decode(bytes) || b.macros[3]!=0.f) return 5;

    // Macros beyond the fourth need the MAC2 block and must survive a round trip.
    a.macros[timox::scfx::kMacroCount-1]=0.75f;
    const auto extended=a.encode();
    if (extended.find("MAC2")==extended.npos || !b.decode(extended) || b.macros!=a.macros || b.encode()!=extended) return 9;
    for (size_t i=bytes.size()+1;i<extended.size();++i)
        if (b.decode(extended.substr(0,i))) return 10;
    auto outOfRange=extended;
    const float bad=2.f;
    std::memcpy(outOfRange.data()+outOfRange.size()-sizeof bad,&bad,sizeof bad);
    if (b.decode(outOfRange)) return 11;

    // Up to kMacroCount named arguments are accepted; one more is reported, not silently dropped.
    std::string args="{ |input";
    for (unsigned i=0;i<timox::scfx::kMacroCount;++i) args+=", a"+std::to_string(i);
    const auto full=args+"| input }";
    const auto fullNames=timox::scfx::argumentLabels(full);
    if (fullNames.back()!="a"+std::to_string(timox::scfx::kMacroCount-1)) return 12;
    timox::scfx::macroRanges(full,fullNames);
    const auto tooMany=args+", extra| input }";
    bool overflow=false;
    timox::scfx::argumentLabels(tooMany,&overflow);
    if (!overflow) return 13;
    try {timox::scfx::macroRanges(tooMany,timox::scfx::argumentLabels(tooMany)); return 14;}
    catch (const std::invalid_argument&) {}
    const auto ranged="// @range a15 -1 1\n"+full;
    if (timox::scfx::macroRanges(ranged,fullNames).back()!=std::array<float,2>{-1,1}) return 15;
    return 0;
}
