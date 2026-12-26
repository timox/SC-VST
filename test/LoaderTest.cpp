// The real loader program facing a simulated engine, across two processes.
// Driver 299 cannot be seen by an installed TimoxVasio, which only looks at driver 1.
#include "audio_transport.h"
#include <commctrl.h>
#include <shlobj.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#define check(v) do { if (!(v)) throw std::runtime_error("line " + std::to_string(__LINE__) + ": " #v); } while (false)
namespace {
constexpr unsigned kDriver = 299;
template <class F> bool eventually(F&& f, unsigned ms = 10000) {
    for (const auto end = GetTickCount64() + ms; GetTickCount64() < end; Sleep(2)) if (f()) return true;
    return f();
}
struct Program {
    PROCESS_INFORMATION info{};
    HWND window = nullptr;
    Program(const std::wstring& exe, const std::wstring& effect) {
        std::wstring line = L"\"" + exe + L"\" --driver-id " + std::to_wstring(kDriver) + L" \"" + effect + L"\"";
        STARTUPINFOW start{sizeof start};
        check(CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &info));
    }
    ~Program() { TerminateProcess(info.hProcess, 9); CloseHandle(info.hThread); CloseHandle(info.hProcess); }
    HWND find() {
        window = nullptr;
        EnumWindows([](HWND h, LPARAM p) -> BOOL {
            auto& self = *reinterpret_cast<Program*>(p);
            DWORD pid = 0; wchar_t name[64]{};
            GetWindowThreadProcessId(h, &pid);
            GetClassNameW(h, name, 64);
            if (pid != self.info.dwProcessId || std::wstring(name) != L"TimoxVasioScLoader") return TRUE;
            self.window = h;
            return FALSE;
        }, reinterpret_cast<LPARAM>(this));
        return window;
    }
    HWND slider(int n) { return GetDlgItem(FindWindowExW(window, nullptr, L"TimoxVasioScLoaderPane", nullptr), 5000 + n); }
    void slide(int n, int position) {
        const HWND s = slider(n);
        check(s);
        SendMessageW(s, TBM_SETPOS, TRUE, position);
        SendMessageW(GetParent(s), WM_HSCROLL, TB_THUMBPOSITION, reinterpret_cast<LPARAM>(s));
    }
    DWORD close() {
        PostMessageW(window, WM_CLOSE, 0, 0);
        check(WaitForSingleObject(info.hProcess, 10000) == WAIT_OBJECT_0);
        DWORD code = 99;
        GetExitCodeProcess(info.hProcess, &code);
        return code;
    }
};
struct Engine {
    DWORD pid;
    unsigned rate, frames;
    std::unique_ptr<AudioClientMapping> control, audio;
    std::mt19937 random{7};
    std::vector<float> sent;
    Engine(DWORD p, unsigned r, unsigned f) : pid(p), rate(r), frames(f) {
        check(eventually([&] { control = AudioClientMapping::OpenEngine(kDriver, pid, 0); return bool(control); }));
        attach();
    }
    void attach() {
        check(control->SetSampleRate(rate) && control->SetBlockFrames(frames));
        control->SetAnnouncedChannels(2, 2);
        control->SetEngineAttached(true);
        control->SignalClient();
        connect(0);
    }
    // Take the buffers published after `old`, as the engine's client manager does.
    void connect(std::uint64_t old) {
        check(eventually([&] {
            const auto epoch = control->PublishedAudioEpoch();
            if (!epoch || epoch == old) return false;
            audio = AudioClientMapping::OpenEngine(kDriver, pid, 0);
            return audio && audio->AudioEpoch() == epoch;
        }));
        check(audio->AckAudioGeneration(rate, frames));
        check(eventually([&] { return control->PublishedClientState() == AudioClientMapping::ClientState::Running; }));
        sent.clear();
    }
    void format(unsigned r, unsigned f) {
        const auto old = control->PublishedAudioEpoch();
        rate = r; frames = f;
        check(control->SetSampleRate(rate) && control->SetBlockFrames(frames));
        control->SignalClient();
        connect(old);
    }
    // One block at a time, waiting for each answer: independent of the speed of the machine.
    // Returns the output; `sent` keeps the whole input since the buffers were opened.
    std::vector<float> run(unsigned blocks) {
        std::uniform_real_distribution<float> noise(-1.f, 1.f);
        std::vector<float> in(frames * 2), out(frames * 2), all;
        for (unsigned b = 0; b < blocks; ++b) {
            for (auto& v : in) v = noise(random);
            sent.insert(sent.end(), in.begin(), in.end());
            check(audio->WriteEngineInput(in.data(), frames));
            audio->SignalClient();
            check(eventually([&] { return audio->ClientOutputAvailable() >= frames; }, 5000));
            check(audio->ReadClientOutput(out.data(), frames) == frames);
            all.insert(all.end(), out.begin(), out.end());
        }
        return all;
    }
    // The last `tail` frames of `out` are the input, `late` samples earlier, times `gain`.
    bool matches(const std::vector<float>& out, float gain, unsigned late, unsigned tail) const {
        for (size_t i = out.size() - tail * 2; i < out.size(); ++i) {
            const auto from = sent.size() - out.size() + i - late * 2;
            if (std::fabs(out[i] - gain * sent[from]) > 1e-6f) { std::printf("frame %zu: %g, expected %g\n", i / 2, out[i], gain * sent[from]); return false; }
        }
        return true;
    }
    // Real time: like the engine's audio callback, take the previous answer then hand over a block.
    void measure(unsigned seconds) {
        LARGE_INTEGER unit, now, next;
        QueryPerformanceFrequency(&unit);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        std::vector<float> in(frames * 2, .1f), out(frames * 2);
        std::vector<double> answers;
        const double period = double(unit.QuadPart) * frames / rate;
        const unsigned blocks = rate / frames * seconds;
        unsigned late = 0;
        QueryPerformanceCounter(&next);
        double due = double(next.QuadPart);
        for (unsigned b = 0; b < blocks; ++b, due += period) {
            LARGE_INTEGER answered{};
            do {
                QueryPerformanceCounter(&now);
                if (!answered.QuadPart && audio->ClientOutputAvailable() >= frames) answered = now;
                SwitchToThread();
            } while (double(now.QuadPart) < due);
            if (b) {
                if (answered.QuadPart) answers.push_back(double(answered.QuadPart - next.QuadPart) * 1e6 / double(unit.QuadPart));
                if (audio->ReadClientOutput(out.data(), frames) != frames) ++late;
            }
            audio->WriteEngineInput(in.data(), frames);
            QueryPerformanceCounter(&next);
            audio->SignalClient();
        }
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);
        std::sort(answers.begin(), answers.end());
        check(!answers.empty());
        std::printf("%u Hz / %u: one block of delay (%.2f ms); answer median %.0f us, 99%% %.0f us, max %.0f us; %u late of %u; queued %u\n",
            rate, frames, 1000. * frames / rate, answers[answers.size() / 2], answers[answers.size() * 99 / 100], answers.back(),
            late, blocks, audio->ClientOutputAvailable() / frames);
        while (audio->ClientOutputAvailable() >= frames || !eventually([&] { return !audio->ClientInputAvailable(); }, 1000))
            audio->ReadClientOutput(out.data(), frames);
        Sleep(20);
        while (audio->ClientOutputAvailable() >= frames) audio->ReadClientOutput(out.data(), frames);
        sent.clear();
    }
};
}
int wmain(int argc, wchar_t** argv) try {
    check(argc >= 3);
    PWSTR local = nullptr;
    check(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local)));
    const auto states = std::filesystem::path(local) / L"Timox" / L"SC Loader";
    CoTaskMemFree(local);
    const auto forget = [&] {
        std::error_code ec;
        for (std::filesystem::directory_iterator i(states, ec), end; !ec && i != end; i.increment(ec))
            if (i->path().filename().wstring().rfind(L"5C10ADE2", 0) == 0) std::filesystem::remove(i->path(), ec);
    };
    forget();
    {
        Program program(argv[1], argv[2]);
        Engine engine(program.info.dwProcessId, 48000, 64);
        check(eventually([&] { return program.find() && program.slider(1); }));
        check(!program.slider(2));
        check(engine.matches(engine.run(200), .5f, 32, 6000));
        std::puts("Effect applied, sample exact, across processes.");
        program.slide(0, 250);
        check(engine.matches(engine.run(200), .25f, 32, 6000));
        std::puts("Setting changed while playing.");
        const HWND bypass = GetDlgItem(program.window, 101);
        SendMessageW(bypass, BM_CLICK, 0, 0);
        check(engine.matches(engine.run(200), 1.f, 32, 6000));
        SendMessageW(bypass, BM_CLICK, 0, 0);
        check(engine.matches(engine.run(200), .25f, 32, 6000));
        std::puts("Bypass aligned with the effect.");
        for (const unsigned frames : {64u, 128u, 256u}) {
            if (frames != 64) engine.format(48000, frames);
            engine.measure(3);
        }
        engine.format(44100, 128);
        check(engine.matches(engine.run(100), .25f, 32, 6000));
        std::puts("Engine format changed.");
        const auto old = engine.control->PublishedAudioEpoch();
        program.slide(1, 1);
        engine.connect(old);
        check(engine.matches(engine.run(100), .25f, 96, 6000));
        std::puts("Effect latency changed.");
        engine.control->SetEngineAttached(false);
        engine.control->SignalClient();
        check(eventually([&] { return !engine.control->PublishedAudioEpoch(); }));
        engine.attach();
        check(engine.matches(engine.run(100), .25f, 96, 6000));
        std::puts("Engine left and came back.");
        engine.control->SetEngineAttached(false);
        engine.control->SignalClient();
        check(eventually([&] { return !engine.control->PublishedAudioEpoch(); }));
        program.slide(0, 750);
        if (argc > 3) Sleep(std::wcstoul(argv[3], nullptr, 10) * 1000);
        check(program.close() == 0);
        check(engine.control->PublishedClientState() == AudioClientMapping::ClientState::Detached);
    }
    {
        Program program(argv[1], argv[2]);
        Engine engine(program.info.dwProcessId, 48000, 64);
        check(engine.matches(engine.run(200), .75f, 32, 6000));
        check(eventually([&] { return program.find() != nullptr; }));
        check(program.close() == 0);
        std::puts("Settings restored at the next start, even those changed without sound.");
    }
    forget();
    return 0;
} catch (const std::exception& e) {
    std::printf("Loader test: %s\n", e.what());
    return 1;
}
