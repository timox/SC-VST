#pragma once
#include "edition.h"
#include "../dsp/Preset.h"
#include "base/source/fstreamer.h"
#include <filesystem>
#include <fstream>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#else
#include <cstdlib>
#endif

namespace timox::scfx {
inline bool readState(Steinberg::IBStream* stream,Preset& preset) {
    if (!stream) return false;
    Steinberg::IBStreamer reader(stream,kLittleEndian);
    Steinberg::uint32 n=0;
    if (!reader.readInt32u(n) || n>Preset::limit) return false;
    std::string bytes(n,'\0');
    return reader.readRaw(bytes.data(),n)==n && preset.decode(bytes);
}
#if SCFX_ROUTING
inline bool validSelection(std::string_view value) {
    auto split=value.find('\n');
    return value.size()<=8192 && split!=value.npos && split>0 && split+1<value.size() &&
        value.find('\n',split+1)==value.npos &&
        value.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=-\n")==value.npos;
}
inline void readRouting(Steinberg::IBStream* stream,bool& active,std::string& selection) {
    active=false; selection="-\n-";
    Steinberg::IBStreamer reader(stream,kLittleEndian);
    Steinberg::uint32 n=0;
    if (!reader.readInt32u(n) || !n || n>8192) return;
    std::string data(n,'\0');
    if (reader.readRaw(data.data(),n)==n && validSelection(data)) {
        selection=std::move(data); active=true;
    }
}
#endif
inline std::filesystem::path library() {
#ifdef __linux__
    if(auto home=std::getenv("XDG_DATA_HOME")) return std::filesystem::path(home)/"sc-vst/Presets";
    if(auto home=std::getenv("HOME")) return std::filesystem::path(home)/".local/share/sc-vst/Presets";
    return {};
#else
    PWSTR path=nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&path))) return {};
    std::filesystem::path root(path);
    CoTaskMemFree(path);
    return root/L"TimoxVasio"/L"SC FX"/L"Presets";
#endif
}
inline bool validName(const std::string& name) {
    return !name.empty() && name.size()<=80 && name.find_first_of("<>:\"/\\|?*")==std::string::npos &&
        name.back()!='.' && name.back()!=' ' && name.find_first_of("\r\n\t")==std::string::npos;
}
inline std::filesystem::path presetPath(const std::string& name) {
    auto root=library();
    return root.empty() || !validName(name) ? std::filesystem::path{} :
        root/std::filesystem::u8path("fx-"+name+".scfx");
}
inline bool loadLocal(const std::filesystem::path& path,Preset& preset) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    auto n=in.tellg();
    if (n<0 || n>static_cast<std::streamoff>(Preset::limit)) return false;
    std::string bytes(static_cast<size_t>(n),'\0');
    in.seekg(0);
    return in.read(bytes.data(),n) && preset.decode(bytes);
}
}
