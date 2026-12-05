#include "../dsp/Preset.h"
int main() {
    timox::scfx::Preset a,b;
    a.notes="line one\nline two"; a.automatic=true; a.wet=0.25f;
    const auto bytes=a.encode();
    if (!b.decode(bytes) || b.encode()!=bytes) return 1;
    for (size_t i=0;i<bytes.size();++i)
        if (b.decode(bytes.substr(0,i)) || b.encode()!=bytes) return 2;
    if (b.decode(bytes+"x")) return 3;
    a.macros={0.1f,0.2f,0.3f,1.f};
    if (!b.decode(a.encode()) || b.macros!=a.macros) return 4;
    return b.decode(bytes) && b.macros[3]==0.f ? 0 : 5;
}
