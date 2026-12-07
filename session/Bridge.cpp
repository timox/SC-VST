#include "Bridge.h"
#include <windows.h>
#include <objbase.h>
#include "audio_transport.h"
#include "LatencyProbe.h"
#include "EngineCheck.h"
#include "VasioQuery.h"
#include "Log.h"
#include <winhttp.h>

#include <algorithm>
#include <condition_variable>
#include <cwctype>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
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

// The plug-in only asks the API whether the engine answers (GET /api/v1/state, 1 s timeouts); checking
// that TimoxVasio is installed is the installer's job.
EngineCheck queryEngine() {
    std::string body;
    const bool reachable=fetchVasioState(body);
    return checkEngine(reachable,body);
}

struct Supervisor {
    Handle job, process;
    // Requests to the relay and its answers. Created before the relay runs, named after its PID.
    Handle request, response;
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
        const auto events=L"Local\\scfx-relay-"+std::to_wstring(pid);
        request.value=CreateEventW(nullptr,FALSE,FALSE,(events+L"-request").c_str());
        response.value=CreateEventW(nullptr,FALSE,FALSE,(events+L"-response").c_str());
        if (!AssignProcessToJobObject(job.value,process.value) || ResumeThread(thread.value)==DWORD(-1)) {
            TerminateProcess(process.value,1);
            throw std::runtime_error("Cannot start isolated SC supervisor.");
        }
    }
    void ask() const { if (request.value) SetEvent(request.value); }
    // True once per answer of the relay.
    bool answered() const { return response.value && WaitForSingleObject(response.value,0)==WAIT_OBJECT_0; }
    ~Supervisor() {
        if (!process.value || WaitForSingleObject(process.value,0)!=WAIT_TIMEOUT) return;
        try { writeFile(dir/L"stop",{}); } catch (...) {}
        ask();
        if (WaitForSingleObject(process.value,12000)==WAIT_TIMEOUT) {
            TerminateJobObject(job.value,1);
            WaitForSingleObject(process.value,1000);
        }
    }
};

}

struct Bridge::Impl {
    std::mutex lifecycle;
    mutable std::mutex state;
    std::thread worker;
    std::atomic<bool> stopping{};
    std::atomic<Mapping*> active{};
    std::atomic<unsigned> readers{};
    std::string message{"Stopped."};
    std::wstring instance;
    std::string label;
    unsigned labelRevision{};

    void report(std::string text) {
        std::lock_guard<std::mutex> lock(state);
        message=std::move(text);
    }
    // Log id: the first 8 hex digits of the instance GUID, as the relay logs them.
    std::string tag() const {
        std::string out;
        for (wchar_t c:instance) if (std::iswxdigit(c) && out.size()<8) out+=static_cast<char>(std::towlower(c));
        return out;
    }
    void log(const std::string& text) const { logEvent("vst",tag(),text); }
    void stopLocked() {
        { std::lock_guard<std::mutex> lock(state); stopping.store(true); }
        retry.notify_all();
        active.store(nullptr);
        if (worker.joinable()) worker.join();
    }

    std::string ports, selection="-\n-";
    // Set by a user action (Appliquer IN/OUT, list opened, Actualiser): ask the relay once, or start
    // a new relay after a failure. Nothing is retried on a timer.
    bool listRequested=false, retryRequested=false;
    std::condition_variable retry;
    bool chain=false;
    unsigned routeRevision{1};
    std::atomic<bool> receive{true}, send{true};
    std::atomic<unsigned long long> missedReturn{}, missedSend{}, skippedInput{};
    LatencyProbe probe;
    std::atomic<unsigned> rate{0};
    std::atomic<bool> inSelected{false}, outSelected{false};
    // True while the relay is up and the transport is acknowledged at the right rate. Without it, IN
    // and OUT fall back to the track: TimoxVasio trouble never takes the SuperCollider effect down.
    std::atomic<bool> connected{false};
    static constexpr int kChunk=256;
    // Audio-thread state of the current host block.
    struct Block {
        Mapping* map=nullptr;
        int frames=0;
        unsigned sent=0, returned=0;
        bool ready=false, sending=false, receiving=false, writeOk=false, full=false;
    } block;

    // The relay is this instance's TimoxVasio client; this thread feeds it the IN/OUT selection and the
    // track label, and opens the audio exchange once TimoxVasio reports routes on the client's ports.
    // A relay that ends (TimoxVasio not started, engine restarted, sample rates differ) is started
    // again after a pause, as long as the plug-in is active; its last message stays visible meanwhile.
    void run(unsigned rate) {
        while (!stopping.load()) {
            session(rate);
            // After a failure, a new relay starts only when the user asks (or the host reactivates us).
            std::unique_lock<std::mutex> lock(state);
            retryRequested=false;
            retry.wait(lock,[this] { return stopping.load() || retryRequested; });
        }
    }
    void session(unsigned rate) {
        try {
            if (instance.empty()) instance=uniqueId();
            Workspace work;
            const auto& dir=work.path;
            writeFile(dir/L"router",{});    // read by the PowerShell fallback: never start SuperCollider
            if (chain) writeFile(dir/L"chain",{});
            unsigned selected=0, labelled=0;
            // No relay while the API does not answer: the error stays on screen and the next try is in 5 s.
            const auto engine=queryEngine();
            if (engine.result==EngineCheck::Result::Unreachable || engine.result==EngineCheck::Result::TooOld)
                throw std::runtime_error("Erreur : "+describe(engine));
            log("API TimoxVasio : "+describe(engine));
            Supervisor supervisor(dir,instance,rate);
            log("relais lance, pid "+std::to_string(supervisor.pid)+", "+std::to_string(rate)+" Hz"+(chain?", mode chaine":""));
            // Only our dedicated, job-owned process represents this instance in TimoxVasio.
            auto map=Mapping::CreateClient(1,supervisor.pid,rate,512);
            if (!map) throw std::runtime_error("Cannot create TimoxVasio client transport.");
            // As the driver's init(): announce the client, which signals the engine (it no longer scans).
            map->PublishClientState(Mapping::ClientState::Initialized);
            struct ReleaseMapping {
                Impl& owner;
                Mapping& map;
                ~ReleaseMapping() {
                    owner.active.store(nullptr);
                    while (owner.readers.load()) std::this_thread::yield();
                    map.PublishClientState(Mapping::ClientState::Detached);
                }
            } release{*this,*map};
            bool channels=false, acknowledged=false, enabled=false;
            std::string graphStatus="Waiting for TimoxVasio...";
            while (!stopping.load()) {
                if (WaitForSingleObject(supervisor.process.value,0)!=WAIT_TIMEOUT) {
                    auto reason=readText(dir/L"done");
                    DWORD code=0; GetExitCodeProcess(supervisor.process.value,&code);
                    log("relais termine, code "+std::to_string(code)+" : "+(reason.empty()?"sans message":reason));
                    throw std::runtime_error(reason.empty() ? "TimoxVasio relay exited." : reason);
                }
                if (!channels && map->EngineAttached() && fs::exists(dir/L"claimed")) {
                    if (map->SampleRate()!=rate) throw std::runtime_error("DAW and TimoxVasio sample rates differ.");
                    Mapping::ChannelMask stereo{};
                    stereo[0]=3;
                    if (!map->SetActiveChannels(stereo,stereo)) throw std::runtime_error("Cannot allocate stereo transport.");
                    map->PublishClientRequestedFormat(rate,map->BlockFrames());
                    map->PublishClientState(Mapping::ClientState::BuffersReady);
                    channels=true;
                    log("transport : canaux stereo alloues");
                }
                if (channels && !acknowledged && map->AudioGenerationAcknowledged()) {
                    map->PublishClientState(Mapping::ClientState::Running);
                    writeFile(dir/L"transport-ready",{});
                    acknowledged=true;
                    log("transport : moteur pret");
                }
                {
                    // Something to tell the relay: write it, then wake it once.
                    std::lock_guard<std::mutex> lock(state);
                    bool changed=false;
                    if (labelled!=labelRevision) { writeInPlace(dir/L"label",label); labelled=labelRevision; changed=true; }
                    if (selected!=routeRevision) {
                        writeFile(dir/L"selection",std::to_string(routeRevision)+"\n"+selection);
                        selected=routeRevision; changed=true;
                    }
                    if (listRequested) { writeFile(dir/L"ports-request",{}); listRequested=false; changed=true; }
                    if (changed) supervisor.ask();
                }
                // Read the relay's files only when it has answered.
                if (supervisor.answered()) {
                    const auto status=readText(dir/L"status");
                    if (!status.empty() && status!=graphStatus) log("etat du relais : "+status);
                    if (!status.empty()) graphStatus=status;
                    const auto flags=readText(dir/L"routing");
                    send.store(flags=="1 1" || flags=="1 0");
                    receive.store(flags=="1 1" || flags=="0 1");
                    enabled=send.load() || receive.load();
                    std::ifstream in(dir/L"ports",std::ios::binary);
                    if (in) {
                        std::string lines{std::istreambuf_iterator<char>(in),{}};
                        std::lock_guard<std::mutex> lock(state);
                        ports=std::move(lines);
                    }
                    report(graphStatus);
                }
                const bool up=!stopping.load() && acknowledged && map->EngineAttached() &&
                    map->AudioGenerationAcknowledged() && map->SampleRate()==rate;
                if (up!=connected.load()) log(up?"connecte":"deconnecte (IN et OUT reviennent a la piste)");
                connected.store(up);
                active.store(up && enabled ? map.get() : nullptr);
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
            }
        } catch (const std::exception& e) {
            connected.store(false);
            log(std::string("session terminee : ")+e.what()+(stopping.load()?" (arret demande)":""));
            if (!stopping.load()) report(std::string(e.what())+"\r\nAppliquer IN/OUT ou Actualiser pour reessayer.");
        }
        connected.store(false);
    }
};

Bridge::Bridge() : impl_(std::make_unique<Impl>()) {}
Bridge::~Bridge() { stop(); }

void Bridge::startRouting(double rate) { launch(rate,false); }
void Bridge::startChain(double rate) { launch(rate,true); }
void Bridge::selectRoutes(const std::string& selection) {
    std::lock_guard<std::mutex> lock(impl_->state);
    impl_->selection=selection;
    const auto split=selection.find('\n');
    impl_->inSelected.store(split!=std::string::npos && selection.substr(0,split)!="-");
    impl_->outSelected.store(split!=std::string::npos && selection.substr(split+1)!="-");
    ++impl_->routeRevision;
    impl_->retryRequested=true;
    impl_->retry.notify_all();
}
void Bridge::refresh() {
    std::lock_guard<std::mutex> lock(impl_->state);
    impl_->listRequested=true;
    impl_->retryRequested=true;
    impl_->retry.notify_all();
}
void Bridge::setLabel(const std::string& label) {
    std::lock_guard<std::mutex> lock(impl_->state);
    if (impl_->label==label) return;
    impl_->label=label;
    ++impl_->labelRevision;
}
std::string Bridge::ports() const {
    std::lock_guard<std::mutex> lock(impl_->state);
    return impl_->ports;
}
void Bridge::launch(double rate,bool chain) {
    std::lock_guard<std::mutex> lock(impl_->lifecycle);
    impl_->stopLocked();
    if (!std::isfinite(rate) || rate<1 || rate>768000) { impl_->report("A valid sample rate is required."); return; }
    {
        std::lock_guard<std::mutex> state(impl_->state);
        impl_->chain=chain; impl_->ports.clear();
        impl_->message="Connexion a TimoxVasio...";
    }
    impl_->missedReturn=0; impl_->missedSend=0; impl_->skippedInput=0;
    impl_->rate.store(static_cast<unsigned>(std::lround(rate)));
    impl_->stopping.store(false);
    impl_->log(std::string("demarrage du client TimoxVasio")+(chain?" (mode chaine)":""));
    try { impl_->worker=std::thread(&Impl::run,impl_.get(),static_cast<unsigned>(std::lround(rate))); }
    catch (const std::exception& e) { impl_->report(e.what()); }
}
void Bridge::stop() {
    std::lock_guard<std::mutex> lock(impl_->lifecycle);
    if (impl_->worker.joinable()) impl_->log("arret du client TimoxVasio (plug-in desactive ou detruit)");
    impl_->stopLocked();
    impl_->report("Stopped.");
}
std::string Bridge::status() const {
    std::lock_guard<std::mutex> lock(impl_->state);
    auto text=impl_->message;
    if (!impl_->connected.load() && (impl_->inSelected.load() || impl_->outSelected.load()))
        text="TimoxVasio indisponible : IN et OUT reviennent a la piste, l'effet SuperCollider continue.\r\n"+text;
    const auto lost=impl_->missedReturn.load(),unsent=impl_->missedSend.load(),skipped=impl_->skippedInput.load();
    if (lost || unsent || skipped)
        text+=" | Frames: entree manquante "+std::to_string(lost)+", sortie manquee "+
            std::to_string(unsent)+", anciennes ignorees "+std::to_string(skipped);
    switch (impl_->probe.state()) {
    case LatencyProbe::State::Running: text+="\r\nMesure de latence en cours..."; break;
    case LatencyProbe::State::TimedOut: text+="\r\nMesure : aucun retour de l'impulsion en 1 s."; break;
    case LatencyProbe::State::Unavailable: text+="\r\nMesure impossible : IN et OUT doivent etre des ports TimoxVasio."; break;
    case LatencyProbe::State::Done: {
        const auto frames=impl_->probe.last();
        const auto hz=impl_->rate.load();
        if (frames>=0 && hz) {
            char ms[32]; std::snprintf(ms,sizeof ms,"%.1f",1000.0*frames/hz);
            text+="\r\nLatence OUT -> IN : "+std::to_string(frames)+" echantillons ("+ms+" ms).";
        }
        break;
    }
    default: break;
    }
    return text;
}
void Bridge::measureLatency() { impl_->probe.request(); }
long Bridge::takeLatency() { return impl_->probe.take(); }
bool Bridge::connected() const noexcept { return impl_->connected.load(); }
bool Bridge::inputExternal() const noexcept {
    return impl_->connected.load() && (impl_->receive.load() || impl_->inSelected.load());
}
bool Bridge::outputExternal() const noexcept {
    return impl_->connected.load() && (impl_->send.load() || impl_->outSelected.load());
}

// One host block: begin, receive (IN), send (OUT), end, all on the audio thread.
void Bridge::begin(int frames) noexcept {
    auto& b=impl_->block;
    impl_->readers.fetch_add(1);
    b.map=impl_->active.load();
    b.frames=frames; b.sent=0; b.returned=0;
    b.ready=b.map && frames>0 && b.map->EngineAttached() && b.map->AudioGenerationAcknowledged();
    b.sending=b.ready && impl_->send.load();
    b.receiving=b.ready && impl_->receive.load();
    b.writeOk=b.sending && static_cast<unsigned>(frames)<=Mapping::kRingCapacityFrames &&
        static_cast<unsigned>(frames)<=Mapping::kRingCapacityFrames-b.map->ClientOutputAvailable();
    if (b.ready) {
        // After a stopped host timeline, skip the backlog accumulated on the independent engine clock.
        std::array<float,Impl::kChunk*2> scratch;
        const unsigned keep=static_cast<unsigned>(frames)+b.map->BlockFrames();
        unsigned queued=b.map->ClientInputAvailable();
        while (queued>keep) {
            const auto dropped=b.map->ReadClientInput(scratch.data(),(std::min)(queued-keep,static_cast<unsigned>(Impl::kChunk)));
            if (!dropped) break;
            if (b.receiving) impl_->skippedInput.fetch_add(dropped,std::memory_order_relaxed);
            queued-=dropped;
        }
    }
    b.full=b.receiving && b.map->ClientInputAvailable()>=static_cast<unsigned>(frames);
    impl_->probe.begin(b.sending && b.receiving,impl_->rate.load());
}
void Bridge::receive(float* const* into,int frames) noexcept {
    auto& b=impl_->block;
    std::array<float,Impl::kChunk*2> data;
    for (int pos=0;pos<frames;) {
        const int n=(std::min)(frames-pos,Impl::kChunk);
        const bool got=b.full && b.map->ReadClientInput(data.data(),static_cast<unsigned>(n))==static_cast<unsigned>(n);
        if (got) b.returned+=n;
        impl_->probe.scan(data.data(),got,n);
        for (int c=0;c<2;++c) if (into[c])
            for (int i=0;i<n;++i) into[c][pos+i]=got && !impl_->probe.running() ? data[2*i+c] : 0.f;
        pos+=n;
    }
}
void Bridge::send(const float* const* from,int frames) noexcept {
    auto& b=impl_->block;
    std::array<float,Impl::kChunk*2> data;
    for (int pos=0;pos<frames;) {
        const int n=(std::min)(frames-pos,Impl::kChunk);
        for (int i=0;i<n;++i) {
            data[2*i]=from[0] ? from[0][pos+i] : 0.f;
            data[2*i+1]=from[1] ? from[1][pos+i] : 0.f;
        }
        impl_->probe.prepare(data.data(),n);   // a measurement replaces OUT by silence and one impulse
        if (b.writeOk) b.writeOk=b.map->WriteClientOutput(data.data(),static_cast<unsigned>(n));
        if (b.writeOk) b.sent+=n;
        pos+=n;
    }
}
void Bridge::end() noexcept {
    auto& b=impl_->block;
    if (b.sending) impl_->missedSend.fetch_add(b.frames-b.sent,std::memory_order_relaxed);
    if (b.receiving) impl_->missedReturn.fetch_add(b.frames-b.returned,std::memory_order_relaxed);
    if (b.map) {
        const auto exchanged=(b.sending && b.receiving)?(std::min)(b.sent,b.returned):(std::max)(b.sent,b.returned);
        b.map->PublishClientExchange(exchanged==static_cast<unsigned>(b.frames)?exchanged:0);
    }
    b.map=nullptr;
    impl_->readers.fetch_sub(1);
}
}
