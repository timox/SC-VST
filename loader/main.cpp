// TimoxVasio SC Loader: one VST3 effect, in its own process, placed on TimoxVasio streams.
#define _WIN32_WINNT 0x0A00
#include "../relay/api.h"
#include "Client.h"
#include "Strip.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/vst/vstspeaker.h"
#include "../probe/Guest.h"
#include "../vst3/LanguagePreference.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include <windows.h>
#include <commctrl.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>

#ifdef _MSC_VER
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='amd64' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

namespace fs = std::filesystem;
using namespace timox;
using probe::Guest;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {
constexpr wchar_t kClass[] = L"TimoxVasioScLoader", kPaneClass[] = L"TimoxVasioScLoaderPane", kTitle[] = L"TimoxVasio SC Loader";
constexpr UINT kService = WM_APP + 1;
constexpr int kLoad = 100, kBypass = 101, kStatus = 102, kFile = 1000, kEffects = 1001, kFirstSlider = 5000;
constexpr int kRows = 64;                            // sliders shown for an effect without a window

std::wstring wide(const std::string& s) {
    std::wstring out(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), int(out.size()));
    return out;
}
std::string utf8(const std::wstring& s) {
    std::string out(WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), int(out.size()), nullptr, nullptr);
    return out;
}

class Loader final : public IPlugFrame {
public:
    Loader(std::uint32_t driver, int port) : french_(scfx::readUiFrench()), publishes_(driver == 1 || port), api_(port ? port : 52525) {
        WNDCLASSEXW c{sizeof c};
        c.lpfnWndProc = proc;
        c.hInstance = GetModuleHandleW(nullptr);
        c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        c.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        c.lpszClassName = kClass;
        RegisterClassExW(&c);
        c.lpfnWndProc = paneProc;
        c.lpszClassName = kPaneClass;
        RegisterClassExW(&c);
        const HDC screen = GetDC(nullptr);
        dpi_ = GetDeviceCaps(screen, LOGPIXELSX);
        ReleaseDC(nullptr, screen);
        NONCLIENTMETRICSW metrics{sizeof metrics};
        if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0)) font_ = CreateFontIndirectW(&metrics.lfMessageFont);
        CreateWindowExW(WS_EX_ACCEPTFILES, kClass, kTitle, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
            px(480), px(200), nullptr, nullptr, c.hInstance, this);
        if (!window_) throw std::runtime_error("window");
        load_ = control(L"BUTTON", text("Charger…", "Load…"), BS_PUSHBUTTON | WS_TABSTOP, kLoad);
        bypass_ = control(L"BUTTON", L"Bypass", BS_AUTOCHECKBOX | BS_PUSHLIKE | WS_TABSTOP, kBypass);
        status_ = control(L"STATIC", L"", SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS | SS_NOPREFIX, kStatus);
        pane_ = CreateWindowExW(0, kPaneClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 0, 0, window_, nullptr, c.hInstance, this);
        client_ = std::make_unique<loader::Client>([this] { PostMessageW(window_, kService, 0, 0); }, driver);
        fit(px(480), px(110));
        ShowWindow(window_, SW_SHOWDEFAULT);
        SetTimer(window_, 1, 33, nullptr);
        refresh();
    }
    ~Loader() {
        unload();
        client_.reset();
        publisher_.reset();
        if (window_) DestroyWindow(window_);
        if (font_) DeleteObject(font_);
    }

    void open(const fs::path& path) {
        auto next = std::make_shared<Guest>();
        if (!next->open(utf8(path.wstring()), "", "")) {
            MessageBoxW(window_, (path.filename().wstring() + L"\n\n" +
                text("Cet effet ne peut pas être chargé. Il faut un effet VST3 64 bits avec une entrée et une sortie stéréo.",
                     "This effect cannot be loaded. A 64-bit VST3 effect with one stereo input and one stereo output is required.")).c_str(),
                kTitle, MB_ICONWARNING);
            return;
        }
        unload();
        guest_ = std::move(next);
        recall();
        SetWindowTextW(window_, (wide(guest_->name) + L" · " + kTitle).c_str());
        if (!showEditor()) showSliders();
        play();
        refresh();
    }
    bool dialog(MSG& message) { return IsDialogMessageW(window_, &message); }

    // IPlugFrame
    tresult PLUGIN_API queryInterface(const TUID id, void** p) override {
        *p = nullptr;
        if (!FUnknownPrivate::iidEqual(id, IPlugFrame::iid) && !FUnknownPrivate::iidEqual(id, FUnknown::iid)) return kNoInterface;
        *p = static_cast<IPlugFrame*>(this);
        return kResultOk;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API resizeView(IPlugView* view, ViewRect* r) override {
        if (view != view_.get() || !r || r->getWidth() < 1 || r->getHeight() < 1) return kResultFalse;
        fit(r->getWidth(), r->getHeight());
        return view->onSize(r);
    }

private:
    const bool french_, publishes_;
    HWND window_ = nullptr, load_ = nullptr, bypass_ = nullptr, status_ = nullptr, pane_ = nullptr;
    HFONT font_ = nullptr;
    int dpi_ = 96, ticks_ = 0, scroll_ = 0, sliderHeight_ = 0;
    std::shared_ptr<Guest> guest_;
    IPtr<IPlugView> view_;
    struct Row { probe::Control* control; HWND name, slider, value; double shown; };
    std::vector<Row> rows_;
    std::unique_ptr<loader::Client> client_;
    loader::Strip strip_;
    std::atomic<bool> bypassed_{false};
    ProcessContext context_{};
    relay::Api api_;
    std::unique_ptr<relay::Publisher> publisher_;
    unsigned published_ = 0;
    int publishTries_ = 0, latency_ = 0;
    ULONGLONG publishAt_ = 0;
    bool sizing_ = false;

    std::wstring text(const char* fr, const char* en) const { return wide(french_ ? fr : en); }
    int px(int v) const { return MulDiv(v, dpi_, 96); }
    int bar() const { return px(44); }
    HWND control(const wchar_t* kind, const std::wstring& label, DWORD style, int id, HWND parent = nullptr) {
        const HWND h = CreateWindowExW(0, kind, label.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, parent ? parent : window_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
        SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
        return h;
    }

    // ---- Audio -------------------------------------------------------------------------------
    void play() {
        client_->start(
            [this](loader::Format f) {
                ProcessSetup setup{kRealtime, kSample32, int32(f.frames), double(f.rate)};
                if (!guest_->prepare(setup, true, true)) return false;
                guest_->requested.fetch_and(kParamValuesChanged | kParamTitlesChanged);   // answered by prepare
                latency_ = int(guest_->audio->getLatencySamples());
                strip_.prepare(f.rate, f.frames, unsigned(latency_), bypassed_);
                context_ = {};
                context_.sampleRate = f.rate;
                context_.tempo = 120;
                context_.timeSigNumerator = context_.timeSigDenominator = 4;
                context_.state = ProcessContext::kPlaying | ProcessContext::kTempoValid | ProcessContext::kTimeSigValid |
                    ProcessContext::kContTimeValid | ProcessContext::kProjectTimeMusicValid;
                return true;
            },
            [this](const float* in, float* out, unsigned frames) {
                strip_.process(in, out, frames, bypassed_, [&](float** src, float** dst) {
                    AudioBusBuffers bus{};
                    bus.numChannels = 2;
                    ProcessData data{};
                    data.processMode = kRealtime;
                    data.numSamples = int32(frames);
                    data.inputs = &bus;
                    data.processContext = &context_;
                    const bool done = guest_->process(data, src, dst);
                    context_.projectTimeSamples += frames;
                    context_.continousTimeSamples += frames;
                    context_.projectTimeMusic = double(context_.projectTimeSamples) / context_.sampleRate * context_.tempo / 60.;
                    return done;
                });
            });
    }
    void unload() {
        client_->stop();
        if (guest_) remember();
        if (view_) {
            view_->setFrame(nullptr);
            view_->removed();
            view_ = nullptr;
        }
        for (auto& r : rows_) for (HWND h : {r.name, r.slider, r.value}) DestroyWindow(h);
        rows_.clear();
        scroll_ = sliderHeight_ = 0;
        ShowScrollBar(pane_, SB_VERT, FALSE);
        guest_.reset();
    }

    // ---- Names in TimoxVasio -----------------------------------------------------------------
    void publish() {
        if (!publishes_ || !guest_ || client_->state() != loader::State::Running) return;
        const auto now = GetTickCount64();
        if (published_ == client_->attachments()) {
            // A failed publication is tried again twice, in case the engine's API opens after its audio.
            if (!publisher_ || publishTries_ >= 3 || publisher_->error().empty() || now < publishAt_) return;
        } else {
            published_ = client_->attachments();
            publishTries_ = 0;
        }
        ++publishTries_;
        publishAt_ = now + 3000;
        wchar_t file[MAX_PATH]{};
        GetModuleFileNameW(nullptr, file, MAX_PATH);
        auto name = guest_->name;
        if (name.size() > 100) {
            size_t cut = 100;
            while (cut && (static_cast<unsigned char>(name[cut]) & 0xC0) == 0x80) --cut;
            name.resize(cut);
        }
        const auto pid = GetCurrentProcessId();
        relay::json report{{"processId", pid}, {"processStart", std::to_string(client_->processStart())},
            {"processName", utf8(fs::path(file).filename().wstring())}, {"displayName", name},
            {"sources", relay::json::array({{{"id", "in"}, {"name", name}, {"inputChannels", {1, 2}}, {"gain", 1}, {"mute", false}}})},
            {"outputs", relay::json::array({{{"id", "out"}, {"name", name + " · OUT"}, {"outputChannels", {1, 2}}, {"gain", 1}}})},
            {"routes", relay::json::array({{{"sourceId", "in"}, {"outputId", "out"}, {"gain", 1}}})}};
        publisher_ = std::make_unique<relay::Publisher>(api_);
        publisher_->set("scloader." + std::to_string(pid), std::move(report));
    }

    // ---- Settings of each effect -------------------------------------------------------------
    std::optional<fs::path> stateFile() const {
        PWSTR folder = nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder))) return {};
        const fs::path root = fs::path(folder) / L"Timox" / L"SC Loader";
        CoTaskMemFree(folder);
        return root / (wide(guest_->uid) + L".state");
    }
    // An effect only hears of a setting through its processing: settings changed while no sound was
    // flowing are handed over now, in a call without samples. The audio must be stopped.
    void deliver() {
        const auto waiting = [](const probe::Control& c) { return c.pending.load() >= 0; };
        if (std::none_of(guest_->controls.begin(), guest_->controls.end(), waiting)) return;
        ProcessSetup setup{kRealtime, kSample32, 256, 48000};
        if (!guest_->active && !guest_->prepare(setup, true, true)) return;
        float silence[2][256]{}, unused[2][256]{};
        float *in[2] = {silence[0], silence[1]}, *out[2] = {unused[0], unused[1]};
        AudioBusBuffers bus{};
        bus.numChannels = 2;
        ProcessData data{};
        data.processMode = kRealtime;
        data.inputs = &bus;
        guest_->process(data, in, out);
    }
    void remember() {
        client_->stop();
        deliver();
        MemoryStream state;
        const auto file = stateFile();
        if (!file || guest_->component->getState(&state) != kResultOk || !state.getSize()) return;
        std::error_code ec;
        fs::create_directories(file->parent_path(), ec);
        auto part = *file;
        part += L"." + std::to_wstring(GetCurrentProcessId());
        std::ofstream out(part, std::ios::binary);
        out.write(state.getData(), std::streamsize(state.getSize()));
        out.close();
        if (out) fs::rename(part, *file, ec);
        if (!out || ec) fs::remove(part, ec);
    }
    void recall() {
        const auto file = stateFile();
        if (!file) return;
        std::ifstream in(*file, std::ios::binary);
        std::string data{std::istreambuf_iterator<char>(in), {}};
        if (data.empty()) return;
        MemoryStream state(data.data(), TSize(data.size()));
        if (guest_->component->setState(&state) != kResultOk) return;
        state.seek(0, IBStream::kIBSeekSet, nullptr);
        guest_->controller->setComponentState(&state);
        guest_->requested.fetch_or(kParamValuesChanged);
        guest_->poll();
    }

    // ---- Window ------------------------------------------------------------------------------
    bool showEditor() {
        view_ = owned(guest_->controller->createView(ViewType::kEditor));
        ViewRect r{};
        if (!view_ || view_->isPlatformTypeSupported(kPlatformTypeHWND) != kResultTrue) { view_ = nullptr; return false; }
        view_->setFrame(this);
        if (FUnknownPtr<IPlugViewContentScaleSupport> scale(view_); scale) scale->setContentScaleFactor(float(dpi_) / 96.f);
        if (view_->getSize(&r) != kResultOk || r.getWidth() < 1 || r.getHeight() < 1) { view_->setFrame(nullptr); view_ = nullptr; return false; }
        fit(r.getWidth(), r.getHeight());
        if (view_->attached(pane_, kPlatformTypeHWND) != kResultOk) { view_->setFrame(nullptr); view_ = nullptr; return false; }
        if (view_->getSize(&r) == kResultOk) fit(r.getWidth(), r.getHeight());
        return true;
    }
    void showSliders() {
        for (auto& c : guest_->controls) {
            if (rows_.size() == kRows) break;
            if (c.info.flags & (ParameterInfo::kIsHidden | ParameterInfo::kIsProgramChange | ParameterInfo::kIsBypass)) continue;
            Row r{&c, control(L"STATIC", wide(c.name), SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS | SS_NOPREFIX, 0, pane_),
                control(TRACKBAR_CLASSW, wide(c.name), TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, kFirstSlider + int(rows_.size()), pane_),
                control(L"STATIC", L"", SS_RIGHT | SS_CENTERIMAGE | SS_NOPREFIX, 0, pane_), -1};
            // A stepped parameter takes one position per step.
            const int range = c.info.stepCount > 0 && c.info.stepCount < 10000 ? c.info.stepCount : 1000;
            SendMessageW(r.slider, TBM_SETRANGEMAX, FALSE, range);
            SendMessageW(r.slider, TBM_SETPAGESIZE, 0, std::max(1, range / 20));
            if (c.info.flags & ParameterInfo::kIsReadOnly) EnableWindow(r.slider, FALSE);
            rows_.push_back(r);
        }
        sliderHeight_ = int(rows_.size()) * px(32) + px(16);
        fit(px(480), std::clamp(sliderHeight_, px(60), px(520)));
        showValues();
    }
    void showValues() {
        for (auto& r : rows_) {
            if (r.shown == r.control->value) continue;
            r.shown = r.control->value;
            const auto range = SendMessageW(r.slider, TBM_GETRANGEMAX, 0, 0);
            SendMessageW(r.slider, TBM_SETPOS, TRUE, LPARAM(std::lround(r.shown * double(range))));
            String128 value{};
            guest_->controller->getParamStringByValue(r.control->info.id, r.shown, value);
            auto label = wide(StringConvert::convert(value));
            const auto units = wide(StringConvert::convert(r.control->info.units));
            if (!units.empty() && label.find(units) == std::wstring::npos) label += L" " + units;
            SetWindowTextW(r.value, label.c_str());
        }
    }
    void slide(HWND slider) {
        for (auto& r : rows_) if (r.slider == slider) {
            const auto range = double(SendMessageW(slider, TBM_GETRANGEMAX, 0, 0));
            const double value = double(SendMessageW(slider, TBM_GETPOS, 0, 0)) / range;
            if (value == r.control->value) return;
            guest_->controller->setParamNormalized(r.control->info.id, value);
            r.control->change(value, false);
            showValues();
        }
    }
    void scroll(int to) {
        RECT r;
        GetClientRect(pane_, &r);
        scroll_ = std::clamp(to, 0, std::max(0, sliderHeight_ - int(r.bottom)));
        place();
    }
    // Give the pane this size, in pixels; the window follows.
    void fit(int width, int height) {
        RECT r{0, 0, std::max(width, px(420)), height + bar()};
        AdjustWindowRect(&r, DWORD(GetWindowLongPtrW(window_, GWL_STYLE)), FALSE);
        sizing_ = true;
        SetWindowPos(window_, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        sizing_ = false;
        place();
    }
    void place() {
        RECT r;
        GetClientRect(window_, &r);
        const int h = px(28), y = (bar() - h) / 2, gap = px(8);
        MoveWindow(load_, gap, y, px(96), h, TRUE);
        MoveWindow(bypass_, gap * 2 + px(96), y, px(72), h, TRUE);
        const int x = gap * 3 + px(168);
        MoveWindow(status_, x, y, std::max(0, int(r.right) - x - gap), h, TRUE);
        MoveWindow(pane_, 0, bar(), r.right, std::max(0, int(r.bottom) - bar()), TRUE);
        if (rows_.empty()) return;
        GetClientRect(pane_, &r);
        SCROLLINFO info{sizeof info, SIF_RANGE | SIF_PAGE | SIF_POS, 0, sliderHeight_ - 1, UINT(r.bottom), scroll_, 0};
        SetScrollInfo(pane_, SB_VERT, &info, TRUE);
        GetClientRect(pane_, &r);
        const int row = px(32), name = px(140), value = px(90);
        for (size_t i = 0; i < rows_.size(); ++i) {
            const int top = px(8) + int(i) * row - scroll_;
            MoveWindow(rows_[i].name, gap, top, name, h, TRUE);
            MoveWindow(rows_[i].slider, gap + name, top, std::max(px(60), int(r.right) - name - value - gap * 3), h, TRUE);
            MoveWindow(rows_[i].value, int(r.right) - value - gap, top, value, h, TRUE);
        }
    }
    void resized() {
        if (sizing_) return;
        place();
        if (!view_ || view_->canResize() != kResultTrue) return;
        RECT r;
        GetClientRect(pane_, &r);
        ViewRect wanted(0, 0, r.right, r.bottom);
        if (view_->checkSizeConstraint(&wanted) == kResultTrue && wanted.getWidth() > 0 && wanted.getHeight() > 0) view_->onSize(&wanted);
    }
    void refresh() {
        const auto format = client_->format();
        std::wstring s;
        switch (client_->state()) {
            case loader::State::Stopped:
                s = text("Chargez un effet, ou déposez ici un fichier .vst3", "Load an effect, or drop a .vst3 file here");
                break;
            case loader::State::Waiting:
                s = text("En attente du son de TimoxVasio", "Waiting for audio from TimoxVasio");
                break;
            case loader::State::Preparing:
                s = text("Connexion à TimoxVasio", "Connecting to TimoxVasio");
                break;
            case loader::State::Refused:
                s = std::to_wstring(format.rate) + L" Hz / " + std::to_wstring(format.frames) +
                    text(" : format refusé par l’effet", ": format refused by the effect");
                break;
            case loader::State::Running: {
                const auto delay = client_->delayBlocks() * format.frames + unsigned(latency_);
                wchar_t line[160];
                swprintf(line, 160, L"%u Hz   ·   %.1f ms   ·   CPU max %.0f %%", format.rate, 1000. * delay / format.rate,
                    100. * client_->takePeakLoad());
                s = line;
                if (strip_.failures()) s += text("   ·   traitement en échec", "   ·   processing failed");
                else if (strip_.nonFinite()) s += text("   ·   échantillons invalides coupés", "   ·   invalid samples muted");
                if (publisher_ && publishTries_ >= 3 && !publisher_->error().empty())
                    s += text("   ·   nom non publié", "   ·   name not published");
            }
        }
        wchar_t shown[256];
        GetWindowTextW(status_, shown, 256);
        if (s != shown) SetWindowTextW(status_, s.c_str());
    }
    void tick() {
        if (guest_) {
            guest_->poll();
            showValues();
            // New latency, buses or a full restart: the effect must be prepared again, audio stopped.
            if (guest_->requested.fetch_and(kParamValuesChanged | kParamTitlesChanged) & (kLatencyChanged | kIoChanged | kReloadComponent)) play();
        }
        publish();
        if (++ticks_ % 15 == 0) refresh();
    }
    void choose() {
        const auto paths = VST3::Hosting::Module::getModulePaths();
        const HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, kFile, text("Choisir un fichier…", "Choose a file…").c_str());
        if (!paths.empty()) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        std::vector<std::pair<std::wstring, std::string>> effects;
        for (const auto& p : paths) effects.emplace_back(fs::path(wide(p)).stem().wstring(), p);
        std::sort(effects.begin(), effects.end(), [](const auto& a, const auto& b) { return _wcsicmp(a.first.c_str(), b.first.c_str()) < 0; });
        for (size_t i = 0; i < effects.size(); ++i) {
            std::wstring label;
            for (auto c : effects[i].first) { label += c; if (c == L'&') label += c; }
            AppendMenuW(menu, MF_STRING, kEffects + i, label.c_str());
        }
        RECT r;
        GetWindowRect(load_, &r);
        const auto chosen = UINT(TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, r.left, r.bottom, 0, window_, nullptr));
        DestroyMenu(menu);
        if (chosen == UINT(kFile)) browse();
        else if (chosen >= UINT(kEffects) && chosen - kEffects < effects.size()) open(wide(effects[chosen - kEffects].second));
    }
    void browse() {
        IFileOpenDialog* dialog = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return;
        const COMDLG_FILTERSPEC filter{L"VST3", L"*.vst3"};
        dialog->SetFileTypes(1, &filter);
        fs::path path;
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->Show(window_)) && SUCCEEDED(dialog->GetResult(&item))) {
            PWSTR name = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &name))) { path = name; CoTaskMemFree(name); }
            item->Release();
        }
        dialog->Release();
        if (!path.empty()) open(path);
    }
    void dropped(HDROP drop) {
        wchar_t path[32768]{};
        DragQueryFileW(drop, 0, path, 32768);
        DragFinish(drop);
        if (*path) open(path);
    }

    LRESULT handle(UINT m, WPARAM w, LPARAM l) {
        switch (m) {
            case WM_COMMAND:
                if (LOWORD(w) == kLoad) choose();
                if (LOWORD(w) == kBypass) bypassed_ = SendMessageW(bypass_, BM_GETCHECK, 0, 0) == BST_CHECKED;
                return 0;
            case WM_SIZE: if (pane_ && w != SIZE_MINIMIZED) resized(); return 0;
            case WM_GETMINMAXINFO: reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize = {px(360), px(100)}; return 0;
            case WM_DROPFILES: dropped(reinterpret_cast<HDROP>(w)); return 0;
            case WM_TIMER: tick(); return 0;
            case kService: client_->service(); publish(); refresh(); return 0;
            case WM_CLOSE: PostQuitMessage(0); return 0;
            case WM_ENDSESSION: if (w && guest_) remember(); return 0;
        }
        return DefWindowProcW(window_, m, w, l);
    }
    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_NCCREATE) {
            auto* self = static_cast<Loader*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->window_ = h;
        }
        auto* self = reinterpret_cast<Loader*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        // Messages sent while the window is being created or destroyed arrive without a client.
        return self && self->client_ ? self->handle(m, w, l) : DefWindowProcW(h, m, w, l);
    }
    static LRESULT CALLBACK paneProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto* self = reinterpret_cast<Loader*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (self && !self->rows_.empty()) {
            if (m == WM_HSCROLL) { self->slide(reinterpret_cast<HWND>(l)); return 0; }
            if (m == WM_MOUSEWHEEL) { self->scroll(self->scroll_ - GET_WHEEL_DELTA_WPARAM(w) * self->px(48) / WHEEL_DELTA); return 0; }
            if (m == WM_VSCROLL) {
                SCROLLINFO info{sizeof info, SIF_TRACKPOS | SIF_PAGE};
                GetScrollInfo(h, SB_VERT, &info);
                const int step = self->px(32), page = int(info.nPage);
                switch (LOWORD(w)) {
                    case SB_LINEUP: self->scroll(self->scroll_ - step); break;
                    case SB_LINEDOWN: self->scroll(self->scroll_ + step); break;
                    case SB_PAGEUP: self->scroll(self->scroll_ - page); break;
                    case SB_PAGEDOWN: self->scroll(self->scroll_ + page); break;
                    case SB_THUMBTRACK: case SB_THUMBPOSITION: self->scroll(info.nTrackPos); break;
                }
                return 0;
            }
        }
        return DefWindowProcW(h, m, w, l);
    }
};
}

// timoxvasio-sc-loader.exe [effect.vst3]
// Tests only: --driver-id N uses a transport the installed engine never looks at; --port N its API.
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    if (FAILED(OleInitialize(nullptr))) return 1;
    const INITCOMMONCONTROLSEX controls{sizeof controls, ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    int result = 1;
    try {
        std::uint32_t driver = 1;
        int port = 0, count = 0;
        fs::path effect;
        const auto arguments = CommandLineToArgvW(GetCommandLineW(), &count);
        for (int i = 1; i < count; ++i) {
            const std::wstring_view a = arguments[i];
            if (a == L"--driver-id" && i + 1 < count) driver = std::wcstoul(arguments[++i], nullptr, 10);
            else if (a == L"--port" && i + 1 < count) port = int(std::wcstol(arguments[++i], nullptr, 10));
            else effect = fs::absolute(arguments[i]);
        }
        LocalFree(arguments);
        Loader loader(driver, port);
        if (!effect.empty()) loader.open(effect);
        MSG message;
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            if (loader.dialog(message)) continue;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        result = 0;
    } catch (const std::exception& e) {
        MessageBoxW(nullptr, wide(e.what()).c_str(), kTitle, MB_ICONERROR);
    }
    OleUninitialize();
    return result;
}
