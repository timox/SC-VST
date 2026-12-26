#include "../dsp/ScDsp.h"
#include <fstream>
#include <filesystem>
using namespace timox::scfx;
int main(int argc,char** argv) {
    if(argc!=2) return 1;
    auto write=[&](const Preset& p){
        std::ofstream out(std::filesystem::path(argv[1])/("fx-"+p.name+".scfx"),std::ios::binary);
        out.exceptions(std::ios::failbit|std::ios::badbit);
        out<<p.encode();
    };
    write(Preset{});
    for(const auto& item:scDspEffects()) write(item.preset());
}
