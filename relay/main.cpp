// scfx-relay.exe — one process per TimoxVasio SC FX instance.
//
// TimoxVasio identifies clients by process. The plug-in creates its audio mapping in the name of
// this relay's PID, so every instance appears as its own client with its own routing slot. The relay
// keeps TimoxVasio.dll loaded (the engine's module scan requires it), drives the TimoxVasio API
// (REST state, application instances, WebSocket configuration.apply) and, in SuperCollider modes,
// runs scsynth and sclang. Audio never passes through this process.
//
// It replaces runtime.ps1 / router.ps1 / session.ps1 and speaks the same file protocol with the
// plug-in in the session directory: claimed, transport-ready, status, routing, ports, selection,
// done, stop, router, chain, edit-N.scd, ok-N, error-N, language-port.
#include "api.h"

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <regex>
#include <thread>

namespace fs = std::filesystem;
using timox::relay::json;
namespace relay = timox::relay;

namespace {
constexpr const char* kDriverName = "TimoxVasio";
const CLSID kDriverClsid = {0xA4D39126, 0x78CB, 0x4D89, {0x9E, 0x0A, 0x54, 0x49, 0x4D, 0x4F, 0x58, 0x56}};

struct Stopped : std::runtime_error { Stopped() : std::runtime_error("Stopped.") {} };
using relay::Api;
using relay::HttpStatus;

std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
std::string lastError(const char* what) {
    return std::string(what) + " (Windows error " + std::to_string(GetLastError()) + ").";
}
fs::path selfPath() {
    std::wstring name(32768, L'\0');
    const auto n = GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size()));
    if (!n || n >= name.size()) throw std::runtime_error("Cannot locate the relay executable.");
    name.resize(n);
    return name;
}
// MSVC command-line quoting, so paths ending in a backslash survive.
std::wstring quote(const std::wstring& arg) {
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') { ++slashes; continue; }
        out.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, L'\\');
    return out + L"\"";
}

// --- session directory shared with the plug-in -----------------------------------------------

struct Child {
    HANDLE process = nullptr;
    DWORD pid = 0;
    std::string name;
};

class Session {
public:
    fs::path dir;
    HANDLE owner = nullptr;
    std::vector<Child> children;

    // Written in place, as the plug-in may hold the file open for reading at any time.
    void write(const char* name, const std::string& text) const {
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
        if (WaitForSingleObject(owner, 0) != WAIT_TIMEOUT || exists("stop")) throw Stopped();
        for (const auto& child : children)
            if (WaitForSingleObject(child.process, 0) != WAIT_TIMEOUT) throw std::runtime_error(child.name + " exited.");
    }
    void pause(int slices, int ms = 150) const {
        for (int i = 0; i < slices; ++i) { Sleep(ms); check(); }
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
    Child start(const fs::path& exe, const std::vector<std::wstring>& args, const char* log) {
        std::wstring cmd = quote(exe.wstring());
        for (const auto& a : args) cmd += L" " + quote(a);
        SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
        auto open = [&](const std::string& name) {
            return CreateFileW((dir / name).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        };
        HANDLE out = open(std::string(log) + ".log"), err = open(std::string(log) + "-error.log");
        HANDLE in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);
        STARTUPINFOW si{};
        si.cb = sizeof si;
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdInput = in; si.hStdOutput = out; si.hStdError = err;
        PROCESS_INFORMATION pi{};
        // Children stay in the plug-in's job object: they die with the host even if this relay crashes.
        const BOOL ok = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
            exe.parent_path().c_str(), &si, &pi);
        for (HANDLE h : {in, out, err}) if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        if (!ok) throw std::runtime_error(lastError(("Cannot start " + utf8(exe.filename().wstring())).c_str()));
        CloseHandle(pi.hThread);
        Child child{pi.hProcess, pi.dwProcessId, utf8(exe.stem().wstring())};
        children.push_back(child);
        return child;
    }
    void stopChildren() {
        for (auto& child : children) {
            if (WaitForSingleObject(child.process, 0) == WAIT_TIMEOUT) {
                TerminateProcess(child.process, 1);
                WaitForSingleObject(child.process, 3000);
            }
            CloseHandle(child.process);
        }
        children.clear();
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
    int firstSlot_ = 1, bridgeSlot_ = 0, scSlot_ = 0;
    std::string bridgeBirth_, peerBirth_;
    DWORD peerPid_ = 0;
    std::vector<relay::Cable> cables_;
    IClassFactory* factory_ = nullptr;
    std::vector<relay::AudioApp> apps_;
    unsigned tick_ = 0;
    std::unique_ptr<relay::Publisher> publisher_;

    std::string label() const;
    void publishNames(const json& state);

    json bridge(const json& state) const {
        const json* c = relay::findClient(state, GetCurrentProcessId(), self_);
        return c ? *c : json();
    }
    json peer(const json& state) const {
        const json* c = peerPid_ ? relay::findClient(state, peerPid_, "scsynth.exe") : nullptr;
        return c ? *c : json();
    }
    void loadDriver();
    void setInstance(const json& client, int index) const;
    int reserve(const json& client);
    void updateRoutes(const std::vector<relay::Cable>& cables, bool remove) const;
    void switchRoutes(const json& state, const std::vector<relay::Cable>& old, const std::vector<relay::Cable>& next) const {
        if (auto payload = relay::switchRoutes(state, old, next)) api_.apply(*payload);
    }
    void refreshApps(const json& state);
    void runRouter();
    void runInsert(int port);
    fs::path superCollider() const;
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

// Name this instance's ports in TimoxVasio (client.routing.publish), and those of the scsynth it runs.
void Relay::publishNames(const json& state) {
    if (!publisher_) return;
    auto report = [](const json& client, const std::string& name) -> json {
        return {{"processId", client["pid"]}, {"processName", relay::field(client, "processName")},
            {"sources", json::array({{{"id", "in"}, {"name", name}, {"inputChannels", {1, 2}}, {"gain", 1}, {"mute", false}}})},
            {"outputs", json::array({{{"id", "out"}, {"name", name}, {"outputChannels", {1, 2}}, {"gain", 1}}})},
            {"routes", json::array()}};
    };
    const auto name = label();
    const auto self = bridge(state);
    if (!self.is_null()) publisher_->set("scfx." + instanceId_, report(self, name));
    const auto sc = peer(state);
    if (!sc.is_null()) publisher_->set("scfx." + instanceId_ + ".sc", report(sc, name + " · SC"));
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

void Relay::updateRoutes(const std::vector<relay::Cable>& cables, bool remove) const {
    for (int i = 0; i < 3; ++i) {
        auto payload = relay::change(api_.state(), cables, remove);
        if (!payload) return;
        try { api_.apply(*payload); return; }
        catch (const std::runtime_error& e) {
            if (i == 2 || std::string(e.what()).find("CONFIGURATION_CONFLICT") == std::string::npos) throw;
        }
    }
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
void Relay::runRouter() {
    const bool chain = session_.exists("chain");
    std::string last, feedback;
    bool complete = false;
    for (;;) {
        session_.check();
        try {
            auto state = api_.state();
            const auto self = bridge(state);
            if (self.is_null() || relay::field(self, "routingProcessStart") != bridgeBirth_)
                throw std::runtime_error("Instance TimoxVasio indisponible.");
            if (relay::field(self, "routingInstance") != "slot" + std::to_string(bridgeSlot_)) {
                setInstance(self, bridgeSlot_);
                session_.pause(1);
                continue;
            }
            const auto& caps = state.contains("capabilities") ? state["capabilities"] : json::object();
            if (caps.value("wasapiProcessLoopback", false) && tick_++ % 10 == 0) refreshApps(state);
            auto ports = relay::routerPorts(state, opt_.ownerPid, GetCurrentProcessId(), apps_, instanceId_);
            json sc;
            if (peerPid_) {
                sc = peer(state);
                if (sc.is_null() || relay::field(sc, "routingProcessStart") != peerBirth_ ||
                    relay::field(sc, "routingInstance") != "slot" + std::to_string(scSlot_))
                    throw std::runtime_error("SuperCollider indisponible.");
                const auto own = "virtual:TimoxVasio:" + std::to_string(peerPid_) + ":";
                ports.erase(std::remove_if(ports.begin(), ports.end(),
                    [&](const relay::PortPair& p) { return relay::startsWith(p.live[0], own); }), ports.end());
            }
            session_.write("ports", relay::portList(ports));
            publishNames(state);
            const auto request = session_.read("selection");
            if (!request.empty() && request != last) {
                std::vector<std::string> parts;
                size_t start = 0;
                for (size_t nl; (nl = request.find('\n', start)) != std::string::npos; start = nl + 1) parts.push_back(request.substr(start, nl - start));
                parts.push_back(request.substr(start));
                if (parts.size() == 3) {
                    try {
                        const std::array<std::string, 2> keys{parts[1], parts[2]};
                        const auto next = chain ? relay::chainCables(ports, keys, self, peerPid_ ? &sc : nullptr, prefix_)
                                                : relay::routerCables(ports, keys, self, prefix_);
                        switchRoutes(state, cables_, next);
                        cables_ = next; feedback.clear(); last = request;
                        state = api_.state();
                    } catch (const std::exception& e) {
                        feedback = e.what();
                        if (feedback.find("CONFIGURATION_CONFLICT") == std::string::npos &&
                            feedback.find("Port absent ou ambigu") == std::string::npos) last = request;
                    }
                }
            }
            auto flags = relay::routingFlags(state, cables_, opt_.rate);
            if (chain) {
                complete = relay::chainComplete(state, cables_, opt_.rate);
                if (!complete) flags = {0, 0};
            }
            session_.write("routing", std::to_string(flags[0]) + " " + std::to_string(flags[1]));
            if (!feedback.empty()) session_.write("status", feedback);
            else if (chain) {
                const std::string stage = peerPid_ ? "IN -> SuperCollider -> OUT" : "IN -> OUT";
                const std::string status = !complete ? "route indisponible" : cables_.empty() ? "piste directe" : "routes actives dans TimoxVasio";
                session_.write("status", stage + " | " + status);
            } else {
                session_.write("status", std::string("Routage - reception ") + (flags[1] ? "on" : "off") + ", envoi " + (flags[0] ? "on" : "off"));
            }
        } catch (const Stopped&) {
            throw;
        } catch (const std::exception& e) {
            session_.write("routing", "0 0");
            session_.write("status", e.what());
        }
        session_.pause(5);
    }
}

// Insert mode: DAW track -> scsynth -> DAW track through four TimoxVasio routes.
void Relay::runInsert(int port) {
    const auto state = api_.state();
    cables_ = relay::insertCables(bridge(state), peer(state), prefix_);
    updateRoutes(cables_, false);
    for (;;) {
        session_.check();
        try {
            const auto now = api_.state();
            const auto self = bridge(now), sc = peer(now);
            if (relay::field(self, "routingProcessStart") != bridgeBirth_ || relay::field(sc, "routingProcessStart") != peerBirth_)
                throw std::runtime_error("ASIO clients changed.");
            setInstance(self, bridgeSlot_);
            setInstance(sc, scSlot_);
            publishNames(now);
            int active = 0;
            for (const auto& c : cables_) if (relay::routeActive(now, c)) ++active;
            if (active == 4 && relay::number(now["engine"], "sampleRate", -1) == opt_.rate) {
                session_.write("routing", "1 1");
                session_.write("status", "Running - scsynth 127.0.0.1:" + std::to_string(port));
            } else {
                session_.write("routing", "0 0");
                session_.write("status", "Bypassed - routing or sample rate changed.");
            }
        } catch (const Stopped&) {
            throw;
        } catch (const std::exception& e) {
            session_.write("routing", "0 0");
            session_.write("status", std::string("Bypassed - ") + e.what());
        }
        session_.pause(8);
    }
}

// Newest SuperCollider-<version> folder in Program Files holding both sclang and scsynth.
fs::path Relay::superCollider() const {
    PWSTR known = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, 0, nullptr, &known))) throw std::runtime_error("Cannot locate Program Files.");
    const fs::path base(known);
    CoTaskMemFree(known);
    const std::wregex pattern(L"^SuperCollider-([0-9.]+)$");
    fs::path best;
    std::vector<int> bestVersion;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(base, ec)) {
        std::wsmatch m;
        const auto name = entry.path().filename().wstring();
        if (!entry.is_directory(ec) || !std::regex_match(name, m, pattern)) continue;
        if (!fs::exists(entry.path() / L"sclang.exe", ec) || !fs::exists(entry.path() / L"scsynth.exe", ec)) continue;
        std::vector<int> version;
        std::wstringstream parts(m[1].str());
        for (std::wstring part; std::getline(parts, part, L'.');) version.push_back(part.empty() ? 0 : std::stoi(part));
        if (best.empty() || version > bestVersion) {best = entry.path(); bestVersion = version;}
    }
    if (best.empty()) throw std::runtime_error("SuperCollider missing from Program Files.");
    return best;
}

int Relay::run() {
    std::string result;
    try {
        session_.owner = OpenProcess(SYNCHRONIZE, FALSE, opt_.ownerPid);
        if (!session_.owner) throw std::runtime_error("Host process unavailable.");
        loadDriver();
        session_.write("status", "Waiting for TimoxVasio...");
        const auto initial = session_.waitFor([&]() -> std::optional<json> {
            try { auto s = api_.state(); if (!bridge(s).is_null()) return s; } catch (const std::exception&) {}
            return std::nullopt;
        }, "TimoxVasio engine unavailable.");
        const auto rate = relay::number(initial->value("engine", json::object()), "sampleRate", -1);
        if (rate != opt_.rate)
            throw std::runtime_error("DAW rate " + std::to_string(opt_.rate) + " Hz; TimoxVasio rate " + std::to_string(rate) + " Hz.");
        bridgeBirth_ = relay::field(bridge(*initial), "routingProcessStart");
        session_.write("claimed", "1");
        session_.waitFor([&] { return session_.exists("transport-ready"); }, "Transport not ready.");
        auto self = bridge(api_.state());
        if (relay::field(self, "routingProcessStart") != bridgeBirth_) throw std::runtime_error("ASIO client changed.");
        bridgeSlot_ = reserve(self);
        publisher_ = std::make_unique<relay::Publisher>(api_);
        publishNames(api_.state());
        const bool router = session_.exists("router");
        if (router && !session_.exists("edit-1.scd")) runRouter();

        const auto sc = superCollider();
        session_.write("status", "Starting SuperCollider...");
        const auto freePort = [] {
            httplib::detail::WSInit init;
            SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
            sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            int len = sizeof addr, port = 0;
            if (s != INVALID_SOCKET && bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) == 0 &&
                getsockname(s, reinterpret_cast<sockaddr*>(&addr), &len) == 0) port = ntohs(addr.sin_port);
            if (s != INVALID_SOCKET) closesocket(s);
            if (!port) throw std::runtime_error("No free UDP port.");
            return port;
        };
        const int port = freePort();
        const auto audio = session_.start(sc / L"scsynth.exe", {L"-u", std::to_wstring(port), L"-l", L"1", L"-B", L"127.0.0.1",
            L"-H", L"ASIO : TimoxVasio", L"-i", L"2", L"-o", L"2", L"-S", std::to_wstring(opt_.rate)}, "scsynth");
        peerPid_ = audio.pid;
        const auto first = session_.waitFor([&]() -> std::optional<json> {
            auto c = peer(api_.state()); if (c.is_null()) return std::nullopt; return c;
        }, "scsynth did not open TimoxVasio.");
        peerBirth_ = relay::field(*first, "routingProcessStart");
        scSlot_ = reserve(*first);
        session_.start(sc / L"sclang.exe", {L"-a", L"--include-path", (sc / L"SCClassLibrary").wstring(), L"--include-path",
            (resources_ / L"SystemOverwrites").wstring(), L"-D", L"-u", std::to_wstring(freePort()),
            (resources_ / L"fx.scd").wstring(), session_.dir.wstring(), std::to_wstring(port)}, "sclang");
        session_.waitFor([&] {
            if (session_.exists("error-1")) throw std::runtime_error(session_.read("error-1"));
            return session_.exists("ok-1") && session_.exists("transport-ready");
        }, "SC effect or TimoxVasio transport did not start.");
        auto state = api_.state();
        if (relay::field(bridge(state), "routingProcessStart") != bridgeBirth_ || relay::field(peer(state), "routingProcessStart") != peerBirth_)
            throw std::runtime_error("ASIO clients changed.");
        setInstance(bridge(state), bridgeSlot_);
        setInstance(peer(state), scSlot_);
        state = api_.state();
        if (relay::field(bridge(state), "routingInstance") != "slot" + std::to_string(bridgeSlot_) ||
            relay::field(peer(state), "routingInstance") != "slot" + std::to_string(scSlot_))
            throw std::runtime_error("Instance claim lost.");
        if (router) runRouter();
        runInsert(port);
    } catch (const std::exception& e) {
        result = e.what();
    }
    if (!cables_.empty()) {
        try {
            if (session_.exists("router")) switchRoutes(api_.state(), cables_, {});
            else updateRoutes(cables_, true);
        } catch (const std::exception& e) {
            result += std::string(" Route cleanup: ") + e.what();
        }
    }
    publisher_.reset();
    session_.stopChildren();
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
