#pragma once
#include "../dsp/Preset.h"
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <vector>
#include <stdexcept>
namespace timox::scfx {
inline std::filesystem::path linuxResources() {
    Dl_info info{};
    static const char anchor=0;
    if (!dladdr(&anchor,&info)) throw std::runtime_error("VST3 resources unavailable");
    return std::filesystem::path(info.dli_fname).parent_path().parent_path()/"Resources";
}
struct BankEntry { Preset preset; std::filesystem::path definition; };
inline const std::vector<BankEntry>& linuxBank() {
    static const auto bank=[]{
        std::vector<BankEntry> entries;
        auto root=linuxResources()/"Bank";
        for(unsigned i=0;i<4096;++i) {
            auto path=root/std::to_string(i);
            std::ifstream f(path.string()+".scfx",std::ios::binary);
            if(!f) break;
            Preset p;
            if(p.decode(std::string(std::istreambuf_iterator<char>(f),{})))
                entries.push_back({std::move(p),path.string()+".scsyndef"});
        }
        return entries;
    }();
    return bank;
}
}
