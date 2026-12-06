// scfx-relay.exe — one process per TimoxVasio SC FX instance.
//
// TimoxVasio identifies clients by process. The plug-in creates its audio mapping in the name of
// this relay's PID, so every instance appears as its own client with its own routing slot. The relay
// keeps TimoxVasio.dll loaded (the engine's module scan requires it), drives the TimoxVasio API
// (REST state, application instances, WebSocket configuration.apply) and names the instance's ports
// (client.routing.publish). Audio never passes through this process, and the relay does not know what
// sits at the other end of a cable: SuperCollider, another DAW or a hardware output are all TimoxVasio
// clients that the user wires in the patchbay or through the plug-in's IN/OUT selectors.
//
// File protocol with the plug-in in the session directory: claimed, transport-ready, label, status,
// routing, ports, selection, chain, stop, done.
#include "api.h"
#include "../session/EngineCheck.h"

#include <windows.h>
#include <objbase.h>
#include <tlhelp32.h>
#include "../session/Log.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;
using timox::relay::json;
namespace relay = timox::relay;

namespace {
constexpr const char* kDriverName = "TimoxVasio";
const CLSID kDriverClsid = {0xA4D39126, 0x78CB, 0x4D89, {0x9E, 0x0A, 0x54, 0x49, 0x4D, 0x4F, 0x58, 0x56}};

struct Stopped : std::runtime_error { explicit Stopped(const char* why = "Stopped.") : std::runtime_error(why) {} };
using relay::Api;
using relay::HttpStatus;

std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
fs::path selfPath() {
    std::wstring name(32768, L'\0');
    const auto n = GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size()));
    if (!n || n >= name.size()) throw std::runtime_error("Cannot locate the relay executable.");
    name.resize(n);
    return name;
}

// --- session directory shared with the plug-in -----------------------------------------------

class Session {
public:
    fs::path dir;
    HANDLE owner = nullptr;
    std::string tag;                       // instance id in the log
    mutable std::string loggedStatus, loggedRouting;

    // Written in place, as the plug-in may hold the file open for reading at any time.
    // Status, routing flags and the final result also go to the log when they change.
    void write(const char* name, const std::string& text) const {
        const std::string key = name;
        if (key == "status" && text != loggedStatus) { loggedStatus = text; timox::scfx::logEvent("relay", tag, "etat : " + text); }
        if (key == "routing" && text != loggedRouting) { loggedRouting = text; timox::scfx::logEvent("relay", tag, "flux OUT IN : " + text); }
        if (key == "done") timox::scfx::logEvent("relay", tag, "fin : " + (text.empty() ? std::string("normale") : text));
        HANDLE file = CreateFileW((dir / name).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return;
        DWORD written = 0;
        WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
        CloseHandle(file);
    }
    bool exists(const std::string& name) const { std::error_code ec; return fs::exists(dir / name, ec); }
    std::string read(const std::string& name) const {
        std::ifstream in(dir / name, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), {}};
    }
    void check() const {
        if (WaitForSingleObject(owner, 0) != WAIT_TIMEOUT) throw Stopped("Arret : processus hote termine.");
        if (exists("stop")) throw Stopped("Arret demande par le plug-in.");
    }
    void pause(int slices, int ms = 150) const {
        for (int i = 0; i < slices; ++i) { Sleep(ms); check(); }
    }
    // Sleeps until the plug-in asks for something (`request` signalled), the host exits or the
    // plug-in asks the relay to stop. Nothing is checked in between: no request, no work.
    // Without the event (plug-in built before it existed), wakes every 750 ms as before.
    void waitRequest(HANDLE request) const {
        HANDLE handles[2] = {owner, request};
        WaitForMultipleObjects(request ? 2 : 1, handles, FALSE, request ? INFINITE : 750);
        check();
    }
    template <class F> auto waitFor(F probe, const char* timeoutMessage) const -> decltype(probe()) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(35);
        do {
            check();
            if (auto value = probe()) return value;
            Sleep(200);
        } while (std::chrono::steady_clock::now() < until);
        throw std::runtime_error(timeoutMessage);
    }
};

// --- relay ---------------------------------------------------------------------------------

struct Options {
    fs::path work;
    long long rate = 0;
    DWORD ownerPid = 0;
    GUID instance{};
};

class Relay {
public:
    explicit Relay(Options options) : opt_(std::move(options)) {
        session_.dir = opt_.work;
        char n[33];
        const auto& g = opt_.instance;
        std::snprintf(n, sizeof n, "%08lx%04x%04x%02x%02x%02x%02x%02x%02x%02x%02x",
            g.Data1, g.Data2, g.Data3, g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
        instanceId_ = n;
        session_.tag = instanceId_;
        prefix_ = "com.timoxvasio.scfx.vst." + instanceId_ + ".";
        // Same first slot as runtime.ps1: the low 16 bits of the GUID.
        firstSlot_ = 1 + static_cast<int>((g.Data1 & 0xFFFF) % 65535);
        self_ = utf8(selfPath().filename().wstring());
        resources_ = selfPath().parent_path();
    }
    int run();

private:
    Options opt_;
    Session session_;
    Api api_;
    std::string instanceId_, prefix_, self_;
    fs::path resources_;
    int firstSlot_ = 1, bridgeSlot_ = 0;
    std::string bridgeBirth_;
    std::vector<relay::Cable> cables_;
    std::array<std::string, 2> selection_{"-", "-"};   // IN and OUT keys last applied, "-" = the track
    std::string ownerStart_;                            // creation time of the host process (ownerPid)
    HANDLE requestEvent_ = nullptr, responseEvent_ = nullptr;   // created by the plug-in, see Supervisor
    IClassFactory* factory_ = nullptr;
    std::vector<relay::AudioApp> apps_;
    std::unique_ptr<relay::Publisher> publisher_;

    std::string label() const;
    void publishNames(const json& state);

    json bridge(const json& state) const {
        const json* c = relay::findClient(state, GetCurrentProcessId(), self_);
        return c ? *c : json();
    }
    void loadDriver();
    void setInstance(const json& client, int index) const;
    int reserve(const json& client);
    void switchRoutes(const json& state, const std::vector<relay::Cable>& old, const std::vector<relay::Cable>& next) const {
        if (auto payload = relay::switchRoutes(state, old, next)) api_.apply(*payload);
    }
    void refreshApps(const json& state);
    std::set<std::uint32_t> ownProcesses() const;
    void runRouter();
};

// Display name for this instance's ports, written by the plug-in (track name) in "label".
std::string Relay::label() const {
    auto text = session_.read("label");
    for (auto& c : text) if (static_cast<unsigned char>(c) < 0x20) c = ' ';
    const auto first = text.find_first_not_of(' ');
    if (first == std::string::npos) return "TimoxVasio SC FX";
    text = text.substr(first, text.find_last_not_of(' ') - first + 1);
    if (text.size() > 120) {                       // the engine accepts 128 bytes; cut on a UTF-8 boundary
        size_t cut = 120;
        while (cut && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) --cut;
        text.resize(cut);
    }
    return text;
}

// Name this instance's ports in TimoxVasio (client.routing.publish).
void Relay::publishNames(const json& state) {
    if (!publisher_) return;
    // The names say where IN and OUT really are: with "Piste", the sound stays inside the plug-in and
    // this client's channels carry nothing, which the API has no other way to express.
    auto fit = [](std::string text) {
        if (text.size() > 127) { size_t cut = 127; while (cut && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) --cut; text.resize(cut); }
        return text;
    };
    const auto name = label();
    // TimoxVasio appends " · In <channel>" to source names.
    const auto inName = fit(name + (selection_[0] == "-" ? " (IN sur la piste, non utilisé)" : ""));
    const auto outName = fit(name + (selection_[1] == "-" ? " · OUT (résultat sur la piste du DAW)" : " · OUT"));
    // The relay is a plug-in insert of the host process: TimoxVasio draws it on the host's band and
    // drops it as soon as this relay, the plug-in process or the DAW exits.
    auto report = [&](const json& client) -> json {
        json r = {{"processId", client["pid"]}, {"processName", relay::field(client, "processName")}, {"displayName", fit(name)},
            {"sources", json::array({{{"id", "in"}, {"name", inName}, {"inputChannels", {1, 2}}, {"gain", 1}, {"mute", false},
                {"hostSide", "replacesTrackInput"}, {"active", selection_[0] != "-"}}})},
            {"outputs", json::array({{{"id", "out"}, {"name", outName}, {"outputChannels", {1, 2}}, {"gain", 1},
                {"hostSide", "replacesTrackOutput"}, {"active", selection_[1] != "-"}}})},
            {"routes", json::array()}};
        if (!ownerStart_.empty())
            r["attachment"] = {{"kind", "pluginInsert"}, {"transport", "sharedMemory"}, {"label", fit(name)}, {"pluginFormat", "vst3"},
                {"pluginProcess", {{"processId", opt_.ownerPid}, {"processStart", ownerStart_}}}};
        return r;
    };
    const auto self = bridge(state);
    if (!self.is_null()) publisher_->set("scfx." + instanceId_, report(self));
}

void Relay::loadDriver() {
    // The engine keeps a client only while its process has TimoxVasio.dll loaded. Load it through
    // the driver's COM class factory without opening an ASIO stream, then lock and pin it: the ASIO
    // SDK's DllCanUnloadNow ignores factory references, so COM could otherwise unload the module.
    const HRESULT hr = CoGetClassObject(kDriverClsid, CLSCTX_INPROC_SERVER, nullptr, IID_IClassFactory,
        reinterpret_cast<void**>(&factory_));
    if (FAILED(hr) || !factory_) {
        char code[16]; std::snprintf(code, sizeof code, "0x%08lX", static_cast<unsigned long>(hr));
        throw std::runtime_error(std::string("TimoxVasio driver not registered (") + code + ").");
    }
    factory_->LockServer(TRUE);
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN, L"TimoxVasio.dll", &module))
        throw std::runtime_error("TimoxVasio.dll not loaded in the relay.");
}

void Relay::setInstance(const json& client, int index) const {
    const auto start = relay::field(client, "routingProcessStart");
    if (client.is_null() || start.empty() || start == "0") throw std::runtime_error("TimoxVasio 1.3.2 multi-instance API required.");
    if (relay::field(client, "routingInstance") == "slot" + std::to_string(index)) return;
    api_.putInstance({{"pid", client["pid"]}, {"processStart", client["routingProcessStart"]}, {"index", index}});
}

// First free slot from the instance's own start point; a slot used by foreign routes is skipped,
// a slot claimed by another process answers 409.
int Relay::reserve(const json& client) {
    for (int i = 0; i < 128; ++i) {
        const int n = 1 + (firstSlot_ - 1 + i) % 65535;
        const auto stem = "virtual:TimoxVasio:app:" + relay::lower(relay::field(client, "processName")) + ":slot" + std::to_string(n) + ":";
        const auto state = api_.state();
        bool unrelated = false;
        for (const auto& r : relay::items(state, "configuredRoutes")) {
            if (relay::startsWith(relay::field(r, "id"), prefix_)) continue;
            if (relay::startsWith(relay::field(r, "sourceEndpointId"), stem) || relay::startsWith(relay::field(r, "destinationEndpointId"), stem))
                unrelated = true;
        }
        if (unrelated) continue;
        try { setInstance(client, n); return n; }
        catch (const HttpStatus& e) { if (e.status != 409) throw; }
    }
    throw std::runtime_error("No free TimoxVasio instance slot.");
}

// The host, this relay and every process it started: never offered as IN or OUT.
std::set<std::uint32_t> Relay::ownProcesses() const {
    std::set<std::uint32_t> own{opt_.ownerPid, GetCurrentProcessId()};
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return own;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof entry;
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry))
        if (entry.th32ParentProcessID == GetCurrentProcessId()) own.insert(entry.th32ProcessID);
    CloseHandle(snapshot);
    return own;
}

// Windowed processes complete the engine's audio-session list as process-loopback capture sources.
void Relay::refreshApps(const json& state) {
    apps_ = relay::reportedApps(state);
    std::set<DWORD> known;
    for (const auto& a : apps_) known.insert(a.processId);
    std::set<DWORD> windowed;
    EnumWindows([](HWND hwnd, LPARAM data) -> BOOL {
        if (IsWindowVisible(hwnd) && !GetWindow(hwnd, GW_OWNER) && GetWindowTextLengthW(hwnd) > 0) {
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            reinterpret_cast<std::set<DWORD>*>(data)->insert(pid);
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&windowed));
    for (DWORD pid : windowed) {
        if (known.count(pid) || pid == opt_.ownerPid || pid == GetCurrentProcessId()) continue;
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!process) continue;
        std::wstring path(32768, L'\0');
        DWORD length = static_cast<DWORD>(path.size());
        FILETIME created{}, exited{}, kernel{}, user{};
        if (QueryFullProcessImageNameW(process, 0, path.data(), &length) && GetProcessTimes(process, &created, &exited, &kernel, &user)) {
            path.resize(length);
            const auto stamp = (static_cast<unsigned long long>(created.dwHighDateTime) << 32) | created.dwLowDateTime;
            apps_.push_back({pid, utf8(path), std::to_string(stamp), utf8(fs::path(path).stem().wstring())});
        }
        CloseHandle(process);
    }
}

// Router and chain modes: follow the plug-in's IN/OUT selection and report the route state.
// Event-driven: one pass per request from the plug-in (Appliquer IN/OUT, list of ports, track name,
// refresh), plus one at start. A pass reads the engine state once, applies a new selection with one
// configuration.apply and reads the state once more to report what TimoxVasio actually holds. The
// relay never checks anything on its own: no timer, no repair loop.
void Relay::runRouter() {
    const bool chain = session_.exists("chain");
    std::string last;
    bool slotChecked = false;
    for (;;) {
        session_.check();
        std::string feedback;
        try {
            auto state = api_.state();
            const auto self = bridge(state);
            if (self.is_null() || relay::field(self, "routingProcessStart") != bridgeBirth_)
                throw std::runtime_error("Instance TimoxVasio indisponible.");
            if (!slotChecked) {
                if (relay::field(self, "routingInstance") != "slot" + std::to_string(bridgeSlot_)) {
                    setInstance(self, bridgeSlot_);
                    session_.pause(1);
                    continue;
                }
                slotChecked = true;
            }
            const auto request = session_.read("selection");
            const bool listWanted = session_.exists("ports-request") || apps_.empty();
            if (listWanted) {
                std::error_code ec; fs::remove(session_.dir / "ports-request", ec);
                const auto& caps = state.contains("capabilities") ? state["capabilities"] : json::object();
                if (caps.value("wasapiProcessLoopback", false)) refreshApps(state);
            }
            auto ports = relay::routerPorts(state, ownProcesses(), apps_, instanceId_);
            session_.write("ports", relay::portList(ports));
            if (!request.empty() && request != last) {
                std::vector<std::string> parts;
                size_t start = 0;
                for (size_t nl; (nl = request.find('\n', start)) != std::string::npos; start = nl + 1) parts.push_back(request.substr(start, nl - start));
                parts.push_back(request.substr(start));
                if (parts.size() == 3) {
                    const std::array<std::string, 2> keys{parts[1], parts[2]};
                    // A conflict means the state read just before is stale: read it again and retry once.
                    for (int attempt = 0; attempt < 2; ++attempt) {
                        try {
                            const auto next = chain ? relay::chainCables(ports, keys, self, nullptr, prefix_)
                                                    : relay::routerCables(ports, keys, self, prefix_);
                            switchRoutes(state, cables_, next);
                            cables_ = next; selection_ = keys;
                            timox::scfx::logEvent("relay", instanceId_, "routes appliquees : " + std::to_string(next.size()) + " cable(s), IN " +
                                (keys[0] == "-" ? "piste" : "port") + ", OUT " + (keys[1] == "-" ? "piste" : "port"));
                            feedback.clear();
                            break;
                        } catch (const std::exception& e) {
                            feedback = e.what();
                            if (attempt || feedback.find("CONFIGURATION_CONFLICT") == std::string::npos) break;
                            state = api_.state();
                            ports = relay::routerPorts(state, ownProcesses(), apps_, instanceId_);
                        }
                    }
                    last = request;     // a failed request is shown, and applied again only when the user asks
                    if (!feedback.empty()) timox::scfx::logEvent("relay", instanceId_, "echec de l'application des routes : " + feedback);
                    state = api_.state();   // what TimoxVasio now holds
                }
            }
            publishNames(state);        // sent only when the names changed
            // The plug-in's own cables, then any route the user drew on this client in TimoxVasio.
            auto flags = relay::routingFlags(state, cables_, opt_.rate);
            bool complete = true;
            if (chain && !cables_.empty()) {
                complete = relay::chainComplete(state, cables_, opt_.rate);
                if (!complete) flags = {0, 0};
            }
            const auto patched = relay::bridgeFlags(state, self, opt_.rate);
            for (int i = 0; i < 2; ++i) flags[i] |= patched[i];
            session_.write("routing", std::to_string(flags[0]) + " " + std::to_string(flags[1]));
            if (!feedback.empty()) session_.write("status", feedback);
            else {
                // IN = what reaches the client's inputs (source of the SC function), OUT = its outputs.
                std::string status = label() + " | IN " + (flags[1] ? "on" : "off") + ", OUT " + (flags[0] ? "on" : "off");
                if (!cables_.empty() && relay::routesMissing(state, cables_)) status += " | routes absentes de TimoxVasio : Appliquer IN/OUT";
                if (chain && !cables_.empty() && !complete) status += " | route IN -> OUT indisponible";
                session_.write("status", status);
            }
        } catch (const Stopped&) {
            throw;
        } catch (const std::exception& e) {
            session_.write("routing", "0 0");
            session_.write("status", e.what());
        }
        if (responseEvent_) SetEvent(responseEvent_);
        session_.waitRequest(requestEvent_);
    }
}

int Relay::run() {
    std::string result;
    try {
        session_.owner = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, opt_.ownerPid);
        if (!session_.owner) throw std::runtime_error("Host process unavailable.");
        // The plug-in process's creation time identifies it to TimoxVasio (attachment.pluginProcess).
        FILETIME created{}, exited{}, kernel{}, user{};
        if (GetProcessTimes(session_.owner, &created, &exited, &kernel, &user))
            ownerStart_ = std::to_string((static_cast<unsigned long long>(created.dwHighDateTime) << 32) | created.dwLowDateTime);
        // Requests from the plug-in and answers to it: two events named after this process, created by
        // the plug-in before it resumed us.
        const auto events = L"Local\\scfx-relay-" + std::to_wstring(GetCurrentProcessId());
        requestEvent_ = OpenEventW(SYNCHRONIZE, FALSE, (events + L"-request").c_str());
        responseEvent_ = OpenEventW(EVENT_MODIFY_STATE, FALSE, (events + L"-response").c_str());
        timox::scfx::logEvent("relay", instanceId_, "demarrage, hote pid " + std::to_string(opt_.ownerPid) + ", " + std::to_string(opt_.rate) + " Hz");
        loadDriver();
        session_.write("status", "Waiting for TimoxVasio...");
        const auto initial = session_.waitFor([&]() -> std::optional<json> {
            try {
                auto s = api_.state();
                if (!bridge(s).is_null()) return s;
                session_.write("status", "Moteur TimoxVasio lance, en attente de la detection de la piste...");
            } catch (const std::exception&) {
                session_.write("status", "Moteur TimoxVasio injoignable (API 127.0.0.1:52525) : lancez TimoxVasio.");
            }
            return std::nullopt;
        }, "Moteur TimoxVasio injoignable : lancez TimoxVasio.");
        const auto engine = timox::scfx::checkEngine(true, initial->dump());
        if (engine.result == timox::scfx::EngineCheck::Result::TooOld) throw std::runtime_error(timox::scfx::describe(engine));
        const auto rate = relay::number(initial->value("engine", json::object()), "sampleRate", -1);
        if (rate != opt_.rate)
            throw std::runtime_error("DAW rate " + std::to_string(opt_.rate) + " Hz; TimoxVasio rate " + std::to_string(rate) + " Hz.");
        bridgeBirth_ = relay::field(bridge(*initial), "routingProcessStart");
        session_.write("claimed", "1");
        session_.waitFor([&] { return session_.exists("transport-ready"); }, "Transport not ready.");
        auto self = bridge(api_.state());
        if (relay::field(self, "routingProcessStart") != bridgeBirth_) throw std::runtime_error("ASIO client changed.");
        bridgeSlot_ = reserve(self);
        timox::scfx::logEvent("relay", instanceId_, "emplacement slot" + std::to_string(bridgeSlot_) + " reserve");
        publisher_ = std::make_unique<relay::Publisher>(api_);
        publishNames(api_.state());
        runRouter();
    } catch (const std::exception& e) {
        result = e.what();
    }
    if (!cables_.empty()) {
        try {
            switchRoutes(api_.state(), cables_, {});
        } catch (const std::exception& e) {
            result += std::string(" Route cleanup: ") + e.what();
        }
    }
    publisher_.reset();
    if (factory_) {factory_->LockServer(FALSE); factory_->Release();}
    if (session_.owner) CloseHandle(session_.owner);
    session_.write("done", result);
    return 0;
}

Options parse(int argc, wchar_t** argv) {
    Options o;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::wstring key = argv[i], value = argv[i + 1];
        if (key == L"--work") o.work = value;
        else if (key == L"--rate") o.rate = std::stoll(value);
        else if (key == L"--owner-pid") o.ownerPid = static_cast<DWORD>(std::stoul(value));
        else if (key == L"--instance") {
            if (FAILED(CLSIDFromString(value.c_str(), &o.instance))) throw std::invalid_argument("Invalid instance ID.");
        }
    }
    if (o.work.empty() || o.rate <= 0 || !o.ownerPid) throw std::invalid_argument("Usage: scfx-relay --work DIR --rate HZ --owner-pid PID --instance {GUID}");
    return o;
}
}

int wmain(int argc, wchar_t** argv) {
    Options options;
    try { options = parse(argc, argv); }
    catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); return 2; }
    // STA like the PowerShell relay, so the driver's apartment-threaded factory loads in this thread.
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 3;
    const int code = Relay(std::move(options)).run();
    CoUninitialize();
    return code;
}
