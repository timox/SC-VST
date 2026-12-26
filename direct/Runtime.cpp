#include "../session/Runtime.h"
#include "Engine.h"
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#else
#include "../linux/Bank.h"
#endif
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace timox::scfx {
namespace {
namespace fs = std::filesystem;

#ifdef __linux__
std::unique_ptr<Engine> compile(double rate,const std::string& code,const std::atomic<bool>& cancel) {
    auto root=linuxResources();
    for(const auto& item:linuxBank()) {
        if(cancel.load()) throw std::runtime_error("Cancelled");
        if(item.preset.code==code)
            return std::make_unique<Engine>(rate,item.definition,root/"plugins",macroRanges(code,argumentLabels(code)));
    }
    throw std::runtime_error("This formula is not in the compiled Linux bank.");
}
#else
struct Workspace {
    fs::path path;
    Workspace() {
        GUID id{};
        wchar_t name[40]{};
        if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id,name,40))
            throw std::runtime_error("Cannot allocate compile session.");
        path=fs::temp_directory_path()/(std::wstring(L"TimoxDirect-")+name);
        if (!fs::create_directory(path)) throw std::runtime_error("Cannot create compile session.");
    }
    ~Workspace() {std::error_code ec; fs::remove_all(path,ec);}
};

fs::path installPath() {
    PWSTR known=nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFiles,0,nullptr,&known)))
        throw std::runtime_error("Cannot locate Program Files.");
    fs::path base(known);
    CoTaskMemFree(known);
    auto root=base/L"SuperCollider-3.14.1";
    if (!fs::exists(root/L"sclang.exe") || !fs::is_directory(root/L"plugins"))
        throw std::runtime_error("SuperCollider 3.14.1 x64 required in Program Files.");
    return root;
}

fs::path resources() {
    static int location;
    HMODULE module=nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&location),&module)) throw std::runtime_error("Cannot locate VST3 module.");
    std::wstring name(32768,0);
    auto n=GetModuleFileNameW(module,name.data(),static_cast<DWORD>(name.size()));
    if (!n || n>=name.size()) throw std::runtime_error("Cannot locate VST3 bundle.");
    name.resize(n);
    return fs::path(name).parent_path().parent_path()/L"Resources"/L"direct";
}

// Restrict inherited handles to sclang's streams, even when the host has other inheritable handles.
struct CompilerStreams {
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
    HANDLE log, input;
    std::vector<unsigned char> storage;
    PPROC_THREAD_ATTRIBUTE_LIST list=nullptr;
    explicit CompilerStreams(const fs::path& path) :
        log(CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&security,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr)),
        input(CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,OPEN_EXISTING,0,nullptr)) {}
    void configure(STARTUPINFOEXW& si) {
        SIZE_T size=0;
        InitializeProcThreadAttributeList(nullptr,1,0,&size);
        storage.resize(size);
        auto* attrs=reinterpret_cast<PPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if (log==INVALID_HANDLE_VALUE || input==INVALID_HANDLE_VALUE ||
            !InitializeProcThreadAttributeList(attrs,1,0,&size)) throw std::runtime_error("Cannot open compiler log.");
        list=attrs;
        handles[0]=log; handles[1]=input;
        if (!UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,handles,sizeof(handles),nullptr,nullptr))
            throw std::runtime_error("Cannot redirect compiler output.");
        si.lpAttributeList=list;
        si.StartupInfo.cb=sizeof(si); si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
        si.StartupInfo.hStdOutput=si.StartupInfo.hStdError=log; si.StartupInfo.hStdInput=input;
    }
    HANDLE handles[2]{};
    ~CompilerStreams() {
        if (list) DeleteProcThreadAttributeList(list);
        if (input!=INVALID_HANDLE_VALUE) CloseHandle(input);
        if (log!=INVALID_HANDLE_VALUE) CloseHandle(log);
    }
};
std::string compilerError(const fs::path& dir) {
    std::ifstream log(dir/L"sclang.log");
    std::string line,details;
    while (std::getline(log,line) && details.size()<8000) {
        if (details.empty() && line.find("ERROR:")==line.npos) continue;
        if (line=="cleaning up OSC") break;
        details+=line.substr(0,8000-details.size())+"\r\n";
    }
    if (!details.empty()) return details;
    std::ifstream fallback(dir/L"error.txt"); std::getline(fallback,line);
    return line.empty()?"Compilation interrompue sans diagnostic.":line;
}
// Only paths controlled by the plug-in enter the command line. The user's formula is read from disk.
std::unique_ptr<Engine> compile(double rate,const std::string& code,const std::atomic<bool>& cancel) {
    const auto ranges=macroRanges(code,argumentLabels(code));
    const auto sc=installPath(), bundle=resources();
    Workspace work;
    std::ofstream source(work.path/L"effect.scd",std::ios::binary);
    source.write(code.data(),code.size()); source.close();
    if (!source) throw std::runtime_error("Cannot save SC formula.");
    auto exe=sc/L"sclang.exe";
    auto quote=[](const fs::path& path){return L"\""+path.wstring()+L"\"";};
    std::wstring cmd=quote(exe)+L" -D -u 0 -a --include-path "+quote(sc/L"SCClassLibrary")+
        L" --include-path "+quote(bundle/L"SystemOverwrites")+L" "+quote(bundle/L"compile.scd")+L" "+quote(work.path)+L" "+std::to_wstring(kMacroCount);
    PROCESS_INFORMATION process{};
    {
        CompilerStreams streams(work.path/L"sclang.log");
        STARTUPINFOEXW si{}; streams.configure(si);
        if (!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,nullptr,
                            sc.c_str(),&si.StartupInfo,&process)) throw std::runtime_error("Cannot launch sclang.");
    }
    CloseHandle(process.hThread);
    auto until=std::chrono::steady_clock::now()+std::chrono::seconds(40);
    while (WaitForSingleObject(process.hProcess,50)==WAIT_TIMEOUT) {
        if (cancel.load() || std::chrono::steady_clock::now()>=until) {
            TerminateProcess(process.hProcess,1); WaitForSingleObject(process.hProcess,INFINITE);
            CloseHandle(process.hProcess); throw std::runtime_error("SC compilation interrupted or timed out.");
        }
    }
    DWORD exitCode=1; GetExitCodeProcess(process.hProcess,&exitCode); CloseHandle(process.hProcess);
    auto def=work.path/L"timoxDirect.scsyndef";
    if (exitCode || !fs::is_regular_file(def)) {
        throw std::runtime_error(compilerError(work.path));
    }
    return std::make_unique<Engine>(rate,def,sc/L"plugins",ranges);
}
#endif
}

struct Runtime::Impl {
    std::thread worker;
    mutable std::mutex mutex;
    std::condition_variable changed;
    std::atomic<bool> cancel{false};
    std::atomic<Engine*> graph{nullptr};
    std::atomic<unsigned> readers{0};
    std::array<std::atomic<float>,kMacroCount> macros{};
    ModExchange modulation;
    std::atomic<float> wet{1};
    std::string code, message="";
    unsigned long long revision=0;
    std::array<std::array<float,Engine::latency+1>,2> dry{};
    int position=0;
    bool wasProcessing=false;
    bool sessionOpen=false;
    double rate=0;
    bool compiling=false;          // a compilation is running for `revision`
    std::string compiled;          // code of the graph currently playing

    void replace(std::unique_ptr<Engine> next) {
        std::unique_ptr<Engine> previous(graph.exchange(next.release()));
        if (previous) while (readers.load()!=0) std::this_thread::yield();
    }
    void run(double rate) {
        unsigned long long last=0;
        while (!cancel.load()) {
            std::string text;
            {
                std::unique_lock<std::mutex> lock(mutex);
                changed.wait(lock,[&]{return cancel.load() || revision!=last;});
                if (cancel.load()) break;
                text=code; last=revision; message="Compilation en cours…"; compiling=true;
            }
            try {
                auto result=compile(rate,text,cancel);
                std::lock_guard<std::mutex> lock(mutex);
                if (last==revision && !cancel.load()) {
                    replace(std::move(result)); compiled=text; message="Compilation réussie.";
                }
                if (last==revision) compiling=false;
            } catch (const std::exception& e) {
                std::lock_guard<std::mutex> lock(mutex);
                if (last==revision) {message=std::string("Échec de compilation :\r\n")+e.what(); compiling=false;}
            }
        }
        replace(nullptr);
    }
};

Runtime::Runtime():impl_(std::make_unique<Impl>()) {}
Runtime::~Runtime(){stop();}
// Start SC is idempotent: while a session runs at this rate, a click with the code already playing
// or being compiled changes nothing (a second click used to cancel the compilation in progress and
// start it again, so the effect seemed to need several clicks). Other code is compiled while the
// current effect keeps playing. A failed compilation is retried.
void Runtime::start(double rate,const std::string& code) {
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        if (impl_->worker.joinable() && impl_->sessionOpen && impl_->rate==rate) {
            const bool playing=impl_->graph.load() && impl_->compiled==code && !impl_->compiling;
            const bool pending=impl_->compiling && impl_->code==code;
            if (playing || pending) return;
            impl_->code=code; ++impl_->revision; impl_->message="Compilation en cours…"; impl_->changed.notify_one();
            return;
        }
    }
    stop();
    if (!std::isfinite(rate) || rate<1 || rate>768000) return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->cancel=false; impl_->code=code; impl_->revision=1; impl_->message="Compilation en cours…";
    impl_->rate=rate; impl_->compiling=false; impl_->compiled.clear();
    try {impl_->worker=std::thread(&Impl::run,impl_.get(),rate);impl_->sessionOpen=true;}
    catch (const std::exception& e) {impl_->message=e.what();}
}
void Runtime::evaluate(const std::string& code) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (!impl_->worker.joinable()) {impl_->message="Cliquez sur Start SC pour lancer la première compilation."; return;}
    impl_->code=code; ++impl_->revision; impl_->changed.notify_one();
}
void Runtime::stop() {
    {std::lock_guard<std::mutex> lock(impl_->mutex); impl_->cancel=true;impl_->sessionOpen=false;}
    impl_->changed.notify_one();
    if (impl_->worker.joinable()) impl_->worker.join();
    std::lock_guard<std::mutex> lock(impl_->mutex); impl_->message=""; impl_->compiling=false; impl_->compiled.clear();
}
bool Runtime::matches(double rate) const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return !impl_->sessionOpen || impl_->rate==rate;
}
std::string Runtime::status(const std::string* selected) const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    ++impl_->readers;
    const auto graph=impl_->graph.load();
    struct Reader { std::atomic<unsigned>& count; ~Reader(){--count;} } reader{impl_->readers};
    const bool stale=graph && selected && *selected!=impl_->compiled;
    const auto message=stale && impl_->message=="Compilation réussie."
        ? "Autre effet actif. Cliquez sur Évaluer le code (Ctrl+Entrée)." : impl_->message;
    return (graph?graph->meter():"CPU DSP  —     /     0 UGens")+"\n"+
        (stale?"SC actif · autre code":graph?"SC actif · effet en cours":impl_->sessionOpen?"SC en attente · aucun effet actif":"SC arrêté")+"\n"+message;
}
void Runtime::setMacro(unsigned index,float value) noexcept {
    if (index<kMacroCount) impl_->macros[index].store(value,std::memory_order_relaxed);
}
float Runtime::macro(unsigned index) const noexcept {
    return index<kMacroCount?impl_->macros[index].load(std::memory_order_relaxed):0.f;
}
void Runtime::setModulation(const Modulation& settings) noexcept {
    impl_->modulation.publish(settings);
}
ModValues Runtime::levels() const noexcept { return impl_->modulation.levels(); }
void Runtime::setMix(float mix) noexcept {
    if (std::isfinite(mix)) impl_->wet.store(std::clamp(mix,0.f,1.f));
}
void Runtime::process(float* const* input,float* const* output,int frames,Transport transport) noexcept {
    if (!output || frames<=0) return;
    ++impl_->readers;
    auto* graph=impl_->graph.load();
    if (graph) {
        std::array<float,kMacroCount> macros;
        for (unsigned i=0;i<kMacroCount;++i) macros[i]=macro(i);
        graph->process(input,output,frames,impl_->wet.load(),macros,transport,impl_->modulation);
        impl_->wasProcessing=true;
    }
    else {
        if (impl_->wasProcessing) {
            impl_->dry={}; impl_->position=0; impl_->wasProcessing=false;
        }
        for (int i=0;i<frames;++i) {
            for (int ch=0;ch<2;++ch) {
                float x=input && input[ch]?input[ch][i]:0.f;
                auto& slot=impl_->dry[ch][impl_->position];
                if (output[ch]) output[ch][i]=Engine::latency?slot:x;
                slot=x;
            }
            if (++impl_->position>=Engine::latency) impl_->position=0;
        }
    }
    --impl_->readers;
}
}
