#include "Runtime.h"
#include <winsock2.h>
#include <windows.h>
#include <objbase.h>
#include "audio_transport.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace timox::scfx {
namespace {
namespace fs = std::filesystem;
using Mapping = AudioClientMapping;

struct Handle {
    HANDLE value{};
    ~Handle() { if (value) CloseHandle(value); }
    Handle() = default;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};

std::wstring uniqueId() {
    GUID id{};
    wchar_t text[40]{};
    if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id,text,40)) throw std::runtime_error("Cannot allocate session ID.");
    return text;
}

fs::path resourcePath() {
    static int marker;
    HMODULE module{};
    std::wstring name(32768,L'\0');
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&marker),&module)) throw std::runtime_error("Cannot locate VST3 module.");
    const auto size = GetModuleFileNameW(module,name.data(),static_cast<DWORD>(name.size()));
    if (!size || size >= name.size()) throw std::runtime_error("Cannot locate VST3 bundle.");
    name.resize(size);
    return fs::path(name).parent_path().parent_path() / L"Resources" / L"session";
}

std::string readText(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    std::array<char,4096> data{};
    in.read(data.data(),data.size());
    return {data.data(),static_cast<size_t>(in.gcount())};
}

void writeFile(const fs::path& path,const std::string& data) {
    auto temp=path;
    temp+=L".tmp";
    std::ofstream out(temp,std::ios::binary|std::ios::trunc);
    out.write(data.data(),static_cast<std::streamsize>(data.size()));
    out.close();
    if (!out) throw std::runtime_error("Cannot write SC session file.");
    fs::rename(temp,path);
}

struct Workspace {
    fs::path path;
    Workspace() : path(fs::temp_directory_path() / (L"TimoxScFx-"+uniqueId())) {
        if (!fs::create_directory(path)) throw std::runtime_error("Cannot create SC session directory.");
    }
    ~Workspace() { std::error_code ec; fs::remove_all(path,ec); }
};

// Overwritten in place: the relay may hold the file open while it reads it.
void writeInPlace(const fs::path& path,const std::string& data) {
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    out.write(data.data(),static_cast<std::streamsize>(data.size()));
}

struct Supervisor {
    Handle job, process;
    DWORD pid{};
    fs::path dir;
    explicit Supervisor(const fs::path& work,const std::wstring& id,unsigned rate) : dir(work) {
        // The native relay represents this instance in TimoxVasio; the PowerShell relay remains as a
        // fallback for bundles built without it.
        const auto relay = resourcePath() / L"scfx-relay.exe";
        fs::path exe;
        std::wstring cmd;
        if (fs::is_regular_file(relay)) {
            exe=relay;
            cmd=L"\""+exe.wstring()+L"\" --work \""+dir.wstring()+L"\" --rate "+std::to_wstring(rate)+
                L" --owner-pid "+std::to_wstring(GetCurrentProcessId())+L" --instance "+id;
        } else {
            const auto script = resourcePath() / L"runtime.ps1";
            if (!fs::is_regular_file(script)) throw std::runtime_error("VST3 session resources missing.");
            wchar_t system[MAX_PATH]{};
            const auto n = GetSystemDirectoryW(system,MAX_PATH);
            if (!n || n>=MAX_PATH) throw std::runtime_error("Cannot locate Windows PowerShell.");
            exe=fs::path(system)/L"WindowsPowerShell"/L"v1.0"/L"powershell.exe";
            cmd=L"\""+exe.wstring()+L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \""+
                script.wstring()+L"\" -Work \""+dir.wstring()+L"\" -Rate "+std::to_wstring(rate)+
                L" -OwnerPid "+std::to_wstring(GetCurrentProcessId())+L" -Instance "+id;
        }
        job.value=CreateJobObjectW(nullptr,nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!job.value || !SetInformationJobObject(job.value,JobObjectExtendedLimitInformation,&limits,sizeof(limits)))
            throw std::runtime_error("Cannot isolate SC processes.");
        STARTUPINFOW si{};
        si.cb=sizeof(si);
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW|CREATE_SUSPENDED,
                            nullptr,dir.c_str(),&si,&pi)) throw std::runtime_error("Cannot launch the TimoxVasio relay.");
        Handle thread;
        thread.value=pi.hThread;
        process.value=pi.hProcess;
        pid=pi.dwProcessId;
        if (!AssignProcessToJobObject(job.value,process.value) || ResumeThread(thread.value)==DWORD(-1)) {
            TerminateProcess(process.value,1);
            throw std::runtime_error("Cannot start isolated SC supervisor.");
        }
    }
    ~Supervisor() {
        if (!process.value || WaitForSingleObject(process.value,0)!=WAIT_TIMEOUT) return;
        try { writeFile(dir/L"stop",{}); } catch (...) {}
        if (WaitForSingleObject(process.value,12000)==WAIT_TIMEOUT) {
            TerminateJobObject(job.value,1);
            WaitForSingleObject(process.value,1000);
        }
    }
};

class Osc {
    SOCKET socket_{INVALID_SOCKET};
    bool initialized_{};
public:
    Osc() {
        WSADATA data{};
        initialized_=WSAStartup(MAKEWORD(2,2),&data)==0;
        if (initialized_) socket_=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
        if (socket_==INVALID_SOCKET) {
            if (initialized_) WSACleanup();
            throw std::runtime_error("Cannot open SC control socket.");
        }
    }
    ~Osc() { closesocket(socket_); WSACleanup(); }
    void send(unsigned port,const char* address,const float* value=nullptr) const {
        std::array<char,64> bytes{};
        const size_t addressBytes=(std::strlen(address)+4)&~size_t(3);
        std::memcpy(bytes.data(),address,std::strlen(address));
        bytes[addressBytes]=',';
        int size=static_cast<int>(addressBytes+4);
        if (value) {
            bytes[addressBytes+1]='f';
            uint32_t bits{};
            std::memcpy(&bits,value,4);
            bits=htonl(bits);
            std::memcpy(bytes.data()+size,&bits,4);
            size+=4;
        }
        sockaddr_in to{};
        to.sin_family=AF_INET;
        to.sin_port=htons(static_cast<uint16_t>(port));
        to.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        if (sendto(socket_,bytes.data(),size,0,reinterpret_cast<const sockaddr*>(&to),sizeof(to))!=size)
            throw std::runtime_error("SC control socket unavailable.");
    }
};
}

struct Runtime::Impl {
    std::mutex lifecycle;
    mutable std::mutex state;
    std::thread worker;
    std::atomic<bool> stopping{};
    std::atomic<float> mix{1.f};
    std::atomic<Mapping*> active{};
    std::atomic<unsigned> readers{};
    std::string source, message{"Stopped."};
    unsigned long long revision{};
    std::wstring instance;
    std::string label;
    unsigned labelRevision{};

    void report(std::string text) {
        std::lock_guard<std::mutex> lock(state);
        message=std::move(text);
    }
    void stopLocked() {
        stopping.store(true);
        active.store(nullptr);
        if (worker.joinable()) worker.join();
    }

    std::atomic<bool> router{};
    std::string ports, selection="-\n-";
    bool chain=false;
    unsigned routeRevision{1};
    std::atomic<bool> receive{true}, send{true};
    std::atomic<unsigned long long> missedReturn{}, missedSend{}, skippedInput{};

    void run(unsigned rate) {
        try {
            if (instance.empty()) instance=uniqueId();
            Workspace work;
            const auto& dir=work.path;
            std::string edit;
            unsigned long long submitted;
            {
                std::lock_guard<std::mutex> lock(state);
                edit=source; submitted=revision;
            }
            if (router) writeFile(dir/L"router",{});
            if (chain) writeFile(dir/L"chain",{});
            if (!edit.empty()) writeFile(dir/L"edit-1.scd",edit);
            unsigned selected=0, labelled=0;
            Supervisor supervisor(dir,instance,rate);
            // Only our dedicated, job-owned process represents this instance in TimoxVasio.
            auto map=Mapping::CreateClient(1,supervisor.pid,rate,512);
            if (!map) throw std::runtime_error("Cannot create TimoxVasio client transport.");
            struct ReleaseMapping {
                Impl& owner;
                Mapping& map;
                ~ReleaseMapping() {
                    owner.active.store(nullptr);
                    while (owner.readers.load()) std::this_thread::yield();
                    map.PublishClientState(Mapping::ClientState::Detached);
                }
            } release{*this,*map};
            Osc osc;
            unsigned serial=1, port=0, step=0;
            bool channels=false, acknowledged=false, enabled=false, editDone=false;
            float sentMix=-1.f;
            std::string graphStatus="Waiting for TimoxVasio...", editError;
            while (!stopping.load()) {
                if (WaitForSingleObject(supervisor.process.value,0)!=WAIT_TIMEOUT) {
                    auto reason=readText(dir/L"done");
                    throw std::runtime_error(reason.empty() ? "SC supervisor exited." : reason);
                }
                if (!channels && map->EngineAttached() && fs::exists(dir/L"claimed")) {
                    if (map->SampleRate()!=rate) throw std::runtime_error("DAW and TimoxVasio sample rates differ.");
                    Mapping::ChannelMask stereo{};
                    stereo[0]=3;
                    if (!map->SetActiveChannels(stereo,stereo)) throw std::runtime_error("Cannot allocate stereo transport.");
                    map->PublishClientRequestedFormat(rate,map->BlockFrames());
                    map->PublishClientState(Mapping::ClientState::BuffersReady);
                    channels=true;
                }
                if (channels && !acknowledged && map->AudioGenerationAcknowledged()) {
                    map->PublishClientState(Mapping::ClientState::Running);
                    writeFile(dir/L"transport-ready",{});
                    acknowledged=true;
                }
                {
                    std::lock_guard<std::mutex> lock(state);
                    if (labelled!=labelRevision) { writeInPlace(dir/L"label",label); labelled=labelRevision; }
                }
                if (router) {
                    std::lock_guard<std::mutex> lock(state);
                    if (selected!=routeRevision) {
                        writeFile(dir/L"selection",std::to_string(routeRevision)+"\n"+selection);
                        selected=routeRevision;
                    }
                }
                if (!edit.empty() && !port) {
                    auto text=readText(dir/L"language-port");
                    if (!text.empty()) {
                        const auto parsed=std::stoul(text);
                        if (!parsed || parsed>65535) throw std::runtime_error("Invalid SC OSC port.");
                        port=static_cast<unsigned>(parsed);
                    }
                }
                if (port) {
                    const float desired=mix.load(std::memory_order_relaxed);
                    if (desired!=sentMix || step%25==0) {
                        osc.send(port,"/timox/scfx/mix",&desired); sentMix=desired;
                    }
                    if (!editDone) {
                        const auto suffix=std::to_wstring(serial);
                        editError=readText(dir/(L"error-"+suffix));
                        editDone=!editError.empty() || fs::exists(dir/(L"ok-"+suffix));
                        if (!editDone && serial>1 && step%4==0) osc.send(port,"/timox/scfx/evaluate");
                    }
                    if (editDone) {
                        bool changed=false;
                        {
                            std::lock_guard<std::mutex> lock(state);
                            if (submitted!=revision) { edit=source;submitted=revision;changed=true; }
                        }
                        if (changed) {
                            writeFile(dir/(L"edit-"+std::to_wstring(++serial)+L".scd"),edit);
                            editDone=false;
                            editError.clear();
                            osc.send(port,"/timox/scfx/evaluate");
                        }
                    }
                }
                if (step++%5==0) {
                    const auto status=readText(dir/L"status");
                    if (!status.empty()) graphStatus=status;
                    std::error_code ec;
                    const auto stamp=fs::last_write_time(dir/L"routing",ec);
                    const auto flags=readText(dir/L"routing");
                    const bool fresh=!ec && fs::file_time_type::clock::now()-stamp<std::chrono::seconds(6);
                    send.store(fresh && (flags=="1 1" || flags=="1 0"));
                    receive.store(fresh && (flags=="1 1" || flags=="0 1"));
                    enabled=router ? send.load() || receive.load() : send.load() && receive.load();
                    if (router) {
                        std::ifstream in(dir/L"ports",std::ios::binary);
                        if (in) {
                            std::string lines{std::istreambuf_iterator<char>(in),{}};
                            std::lock_guard<std::mutex> lock(state);
                            ports=std::move(lines);
                        }
                    }
                    report(editError.empty() ? graphStatus : editError);
                }
                active.store(!stopping.load() && acknowledged && enabled && map->EngineAttached() &&
                    map->AudioGenerationAcknowledged() && map->SampleRate()==rate ? map.get() : nullptr);
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
            }
        } catch (const std::exception& e) { report(e.what()); }
    }
};

Runtime::Runtime() : impl_(std::make_unique<Impl>()) {}
Runtime::~Runtime() { stop(); }

void Runtime::start(double rate,const std::string& code) {
    launch(rate,code,false);
}
void Runtime::startRouting(double rate) { launch(rate,{},true); }
void Runtime::startChain(double rate,const std::string& code) { launch(rate,code,true,true); }
void Runtime::selectRoutes(const std::string& selection) {
    std::lock_guard<std::mutex> lock(impl_->state);
    impl_->selection=selection;
    ++impl_->routeRevision;
}
void Runtime::setLabel(const std::string& label) {
    std::lock_guard<std::mutex> lock(impl_->state);
    if (impl_->label==label) return;
    impl_->label=label;
    ++impl_->labelRevision;
}
std::string Runtime::ports() const {
    std::lock_guard<std::mutex> lock(impl_->state);
    return impl_->ports;
}
void Runtime::launch(double rate,const std::string& code,bool router,bool chain) {
    std::lock_guard<std::mutex> lock(impl_->lifecycle);
    impl_->stopLocked();
    if (!std::isfinite(rate) || rate<1 || rate>768000 || (!router && code.empty())) {
        impl_->report("A valid sample rate and SC function are required."); return;
    }
    {
        std::lock_guard<std::mutex> state(impl_->state);
        impl_->chain=chain; impl_->router=router; impl_->ports.clear();
        impl_->source=code; ++impl_->revision;
        impl_->message=router?"Connexion a TimoxVasio...":"Starting SuperCollider...";
    }
    impl_->missedReturn=0; impl_->missedSend=0; impl_->skippedInput=0;
    impl_->stopping.store(false);
    try { impl_->worker=std::thread(&Impl::run,impl_.get(),static_cast<unsigned>(std::lround(rate))); }
    catch (const std::exception& e) { impl_->report(e.what()); }
}

void Runtime::stop() {
    std::lock_guard<std::mutex> lock(impl_->lifecycle);
    impl_->stopLocked();
    impl_->report("Stopped.");
}

void Runtime::evaluate(const std::string& code) {
    std::lock_guard<std::mutex> lock(impl_->state);
    impl_->source=code; ++impl_->revision;
}

std::string Runtime::status() const {
    std::lock_guard<std::mutex> lock(impl_->state);
    const auto lost=impl_->missedReturn.load(),unsent=impl_->missedSend.load(),skipped=impl_->skippedInput.load();
    if (!lost && !unsent && !skipped) return impl_->message;
    return impl_->message+" | Frames: retour manquant "+std::to_string(lost)+", envoi manque "+
        std::to_string(unsent)+", anciennes ignorees "+std::to_string(skipped);
}

void Runtime::setMix(float value) noexcept {
    if (std::isfinite(value)) impl_->mix.store(std::clamp(value,0.f,1.f),std::memory_order_relaxed);
}

void Runtime::process(float* const* input,float* const* output,int frames) noexcept {
    if (!output || frames<=0) return;
    impl_->readers.fetch_add(1);
    Mapping* map=impl_->active.load();
    constexpr int chunk=256;
    std::array<float,chunk*2> send,receive;
    const bool ready=map && map->EngineAttached() && map->AudioGenerationAcknowledged();
    const bool sending=ready && impl_->send.load(), receiving=ready && impl_->receive.load();
    bool writeOk=sending &&
        static_cast<unsigned>(frames)<=Mapping::kRingCapacityFrames &&
        static_cast<unsigned>(frames)<=Mapping::kRingCapacityFrames-map->ClientOutputAvailable();
    if (ready) {
        // After a stopped host timeline, skip the backlog accumulated on the independent engine clock.
        const unsigned keep=static_cast<unsigned>(frames)+map->BlockFrames();
        unsigned queued=map->ClientInputAvailable();
        while (queued>keep) {
            const auto dropped=map->ReadClientInput(receive.data(),(std::min)(queued-keep,static_cast<unsigned>(chunk)));
            if (!dropped) break;
            if (receiving) impl_->skippedInput.fetch_add(dropped,std::memory_order_relaxed);
            queued-=dropped;
        }
    }
    const bool externalInput=ready && impl_->router && impl_->receive.load();
    const bool wet=receiving && map->ClientInputAvailable()>=static_cast<unsigned>(frames);
    unsigned sentFrames=0,returnedFrames=0;
    for (int pos=0;pos<frames;) {
        const int n=(std::min)(frames-pos,chunk);
        for (int i=0;i<n;++i) {
            send[2*i]=input && input[0] ? input[0][pos+i] : 0.f;
            send[2*i+1]=input && input[1] ? input[1][pos+i] : 0.f;
        }
        if (writeOk) writeOk=map->WriteClientOutput(send.data(),static_cast<unsigned>(n));
        if (writeOk) sentFrames+=n;
        const bool returned=wet && map->ReadClientInput(receive.data(),n)==static_cast<unsigned>(n);
        if (returned) returnedFrames+=n;
        const auto& data=returned ? receive : send;
        for (int c=0;c<2;++c) if (output[c]) {
            for (int i=0;i<n;++i) output[c][pos+i]=externalInput && !returned ? 0.f : data[2*i+c];
        }
        pos+=n;
    }
    if (sending) impl_->missedSend.fetch_add(frames-sentFrames,std::memory_order_relaxed);
    if (receiving) impl_->missedReturn.fetch_add(frames-returnedFrames,std::memory_order_relaxed);
    if (map) {
        const auto exchanged=(sending && receiving)?(std::min)(sentFrames,returnedFrames):(std::max)(sentFrames,returnedFrames);
        map->PublishClientExchange(exchanged==static_cast<unsigned>(frames)?exchanged:0);
    }
    impl_->readers.fetch_sub(1);
}
}
