#include "../session/Runtime.h"
#include "Engine.h"
#include <windows.h>
#include <shlobj.h>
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

namespace timox::scfx {
namespace {
namespace fs = std::filesystem;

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
        L" --include-path "+quote(bundle/L"SystemOverwrites")+L" "+quote(bundle/L"compile.scd")+L" "+quote(work.path);
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,
                        sc.c_str(),&si,&process)) throw std::runtime_error("Cannot launch sclang.");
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
        std::ifstream error(work.path/L"error.txt"); std::string message;
        std::getline(error,message);
        throw std::runtime_error(message.empty()?"SC compilation failed.":message);
    }
    return std::make_unique<Engine>(rate,def,sc/L"plugins",ranges);
}
}

struct Runtime::Impl {
    std::thread worker;
    mutable std::mutex mutex;
    std::condition_variable changed;
    std::atomic<bool> cancel{false};
    std::atomic<Engine*> graph{nullptr};
    std::atomic<unsigned> readers{0};
    std::array<std::atomic<float>,4> macros{{0.f,0.f,0.f,0.f}};
    std::atomic<float> wet{1};
    std::string code, message="Stopped.";
    unsigned long long revision=0;
    std::array<std::array<float,Engine::latency+1>,2> dry{};
    int position=0;
    bool wasProcessing=false;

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
                text=code; last=revision; message="Compiling SC...";
            }
            try {
                auto result=compile(rate,text,cancel);
                std::lock_guard<std::mutex> lock(mutex);
                if (last==revision && !cancel.load()) {
                    replace(std::move(result)); message="Running - embedded scsynth";
                }
            } catch (const std::exception& e) {
                std::lock_guard<std::mutex> lock(mutex); message=e.what();
            }
        }
        replace(nullptr);
    }
};

Runtime::Runtime():impl_(std::make_unique<Impl>()) {}
Runtime::~Runtime(){stop();}
void Runtime::start(double rate,const std::string& code) {
    stop();
    if (!std::isfinite(rate) || rate<1 || rate>768000) return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->cancel=false; impl_->code=code; impl_->revision=1; impl_->message="Compiling SC...";
    try {impl_->worker=std::thread(&Impl::run,impl_.get(),rate);}
    catch (const std::exception& e) {impl_->message=e.what();}
}
void Runtime::evaluate(const std::string& code) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (!impl_->worker.joinable()) {impl_->message="Start SC before evaluating."; return;}
    impl_->code=code; ++impl_->revision; impl_->changed.notify_one();
}
void Runtime::stop() {
    {std::lock_guard<std::mutex> lock(impl_->mutex); impl_->cancel=true;}
    impl_->changed.notify_one();
    if (impl_->worker.joinable()) impl_->worker.join();
    std::lock_guard<std::mutex> lock(impl_->mutex); impl_->message="Stopped.";
}
std::string Runtime::status() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    ++impl_->readers;
    const auto graph=impl_->graph.load();
    struct Reader { std::atomic<unsigned>& count; ~Reader(){--count;} } reader{impl_->readers};
    return (graph?graph->meter():"CPU DSP  —     /     0 UGens")+"\n"+impl_->message;
}
void Runtime::setMacro(unsigned index,float value) noexcept { impl_->macros[index].store(value,std::memory_order_relaxed); }
float Runtime::macro(unsigned index) const noexcept { return impl_->macros[index].load(std::memory_order_relaxed); }
void Runtime::setMix(float mix) noexcept {
    if (std::isfinite(mix)) impl_->wet.store(std::clamp(mix,0.f,1.f));
}
void Runtime::process(float* const* input,float* const* output,int frames) noexcept {
    if (!output || frames<=0) return;
    ++impl_->readers;
    auto* graph=impl_->graph.load();
    if (graph) {
        graph->process(input,output,frames,impl_->wet.load(),{macro(0),macro(1),macro(2),macro(3)});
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
