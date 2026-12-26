#include "../vst3/ids.h"
#include "../vst3/LanguagePreference.h"
#include <vector>
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/gui/iplugview.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include <windows.h>
#include <commctrl.h>
#include <cstdio>

#include "../dsp/Preset.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <thread>

using namespace Steinberg;
using namespace Steinberg::Vst;
#ifdef SCFX_DIRECT
static bool checkAudio(IPluginFactory* factory, HostApplication* host,IEditController* controller,HWND dialog) {
    IComponent* raw = nullptr;
    if (factory->createInstance(timox::scfx::ProcessorUid, IComponent::iid,
                                reinterpret_cast<void**>(&raw)) != kResultOk) return false;
    auto component = owned(raw);
    FUnknownPtr<IAudioProcessor> audio(component);
    FUnknownPtr<IConnectionPoint> connection(component);
    if (!audio || !connection || component->initialize(host) != kResultOk) return false;
    FUnknownPtr<IConnectionPoint> editor(controller);
    editor->connect(connection); connection->connect(editor);
    ProcessSetup setup{kRealtime, kSample32, 127, 48000.};
    if (audio->setupProcessing(setup) != kResultOk || component->setActive(true) != kResultOk ||
        audio->getLatencySamples() != 64) return false;
    audio->setProcessing(true);
    timox::scfx::Preset preset;
    preset.code = "// @range d 1 3\n{ |input, a, b, c, d|\n var gain = (d - 1) / 2;\n input * gain\n}";
    const auto bytes = preset.encode();
    auto start = owned(new HostMessage);
    start->setMessageID("start");
    start->getAttributes()->setBinary("preset", bytes.data(), static_cast<uint32>(bytes.size()));
    if (connection->notify(start) != kResultOk) return false;

    std::array<float,127> left, right;
    float* channels[] = {left.data(), right.data()};
    AudioBusBuffers bus{};
    bus.numChannels = 2;
    bus.channelBuffers32 = channels;
    ProcessData data{};
    data.numInputs = data.numOutputs = 1;
    data.inputs = data.outputs = &bus;
    data.numSamples = 127;
    ParameterChanges automation(1);
    int32 queueIndex=0,pointIndex=0;
    automation.addParameterData(4,queueIndex)->addPoint(0,0.5,pointIndex);
    data.inputParameterChanges=&automation;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(50);
    bool ok = false;
    while (std::chrono::steady_clock::now() < deadline) {
        left.fill(0.5f);
        right.fill(-0.25f);
        if (audio->process(data) != kResultOk) break;
        if (ok && left.back()==0.375f && right.back()==-0.1875f) break;
        if (std::all_of(left.begin(),left.end(),[](float x){ return x == 0.25f; }) &&
            std::all_of(right.begin(),right.end(),[](float x){ return x == -0.125f; })) {
            if (ok) continue;
            ok=true;
            automation.clearQueue();
            automation.addParameterData(4,queueIndex)->addPoint(0,0.75,pointIndex);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    ok=ok && left.back()==0.375f && right.back()==-0.1875f;
    if (ok) {
        for (int i=0;i<110;++i) audio->process(data);
        SendMessageW(dialog,WM_TIMER,1,0);
        wchar_t meter[128]{};
        GetDlgItemTextW(dialog,235,meter,128);
        const std::wstring measured(meter);
        ok=measured.find(L" %")!=measured.npos && measured.find(L" UGens")!=measured.npos &&
            measured.find(L"/     0 UGens")==measured.npos;
    }
    if (ok) {
        auto checkDisplay=[&](const wchar_t* state,const wchar_t* diagnostic) {
            for (int attempt=0;attempt<400;++attempt) {
                SendMessageW(dialog,WM_TIMER,1,0);
                wchar_t engine[128]{},log[2048]{};
                GetDlgItemTextW(dialog,236,engine,128);
                GetDlgItemTextW(dialog,211,log,2048);
                if (wcsstr(engine,state) && wcsstr(log,diagnostic)) return true;
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
            }
            return false;
        };
        SetDlgItemTextW(dialog,204,L"{ |input| input * unknownGain }");
        SendDlgItemMessageW(dialog,209,BM_CLICK,0,0);
        ok=checkDisplay(L"SC actif",L"unknownGain");
        SendDlgItemMessageW(dialog,210,BM_CLICK,0,0);
        ok=ok && checkDisplay(L"SC arr",L"");
        SetDlgItemTextW(dialog,204,L"@range gauche 0.001 0.7\r\n{ |input, gauche| input * gauche }");
        SendDlgItemMessageW(dialog,208,BM_CLICK,0,0);
        ok=ok && checkDisplay(L"SC en attente",L"// @range");
    }
    if (!ok) {
        SendMessageW(dialog,WM_TIMER,1,0);
        wchar_t status[512]{};
        GetDlgItemTextW(dialog,211,status,512);
        std::fwprintf(stderr,L"Macro output %f / %f; %ls\n",left[0],right[0],status);
    }
    editor->disconnect(connection); connection->disconnect(editor);
    audio->setProcessing(false);
    component->setActive(false);
    component->terminate();
    return ok;
}
#endif
#ifndef SCFX_DIRECT
// Explicit integration test: the selected input feeds this test instance only.
static bool checkRouter(IPluginFactory* factory, HostApplication* host, IEditController* controller, HWND dlg, const wchar_t* sourceLabel) {
    IComponent* raw=nullptr;
    if (factory->createInstance(timox::scfx::ProcessorUid,IComponent::iid,reinterpret_cast<void**>(&raw))!=kResultOk) return false;
    auto component=owned(raw);
    FUnknownPtr<IAudioProcessor> audio(component);
    FUnknownPtr<IConnectionPoint> processor(component), editor(controller);
    if (!audio || !processor || !editor || component->initialize(host)!=kResultOk) return false;
    ProcessSetup setup{kRealtime,kSample32,512,48000.};
    if (audio->setupProcessing(setup)!=kResultOk || component->setActive(true)!=kResultOk) return false;
    editor->connect(processor); processor->connect(editor);
    // With scfx_router_peer.exe: phase 1 takes IN from the peer and expects its signal on the track
    // (SC is not started, so the function is bypassed); phase 2 sends the track to the peer through
    // OUT, which the peer checks on its side. With another source, only phase 1 runs.
    const bool duplex=std::wstring(sourceLabel)==L"scfx_router_peer.exe";
    int phase=1, matched=0, after=0;
    bool applied=false, confirmed=false;
    std::array<float,512> left{},right{};
    float* channels[]={left.data(),right.data()};
    AudioBusBuffers bus{};bus.numChannels=2;bus.channelBuffers32=channels;
    ProcessData data{};data.numInputs=data.numOutputs=1;data.inputs=data.outputs=&bus;data.numSamples=512;
    audio->setProcessing(true);
    const auto start=std::chrono::steady_clock::now();
    for (int i=0;i<4800;++i) {
        if (i%24==0) {
            SendMessageW(dlg,WM_TIMER,1,0);
            if (!applied) {
                const int pick=phase==1?213:214, other=phase==1?214:213;
                const auto index=SendDlgItemMessageW(dlg,pick,CB_FINDSTRING,-1,reinterpret_cast<LPARAM>(sourceLabel));
                if (index!=CB_ERR) {
                    SendDlgItemMessageW(dlg,pick,CB_SETCURSEL,index,0);
                    SendDlgItemMessageW(dlg,other,CB_SETCURSEL,0,0);   // the track
                    SendDlgItemMessageW(dlg,215,BM_CLICK,0,0); applied=true;
                }
            }
            wchar_t status[600]{};
            GetDlgItemTextW(dlg,262,status,600);
            confirmed=std::wstring(status).find(phase==1?L"IN on":L"OUT on")!=std::wstring::npos;
            if (i%192==0) std::wprintf(L"%ls\n",status);
        }
        left.fill(-0.375f);right.fill(0.25f);
        if (audio->process(data)!=kResultOk) break;
        if (phase==1) {
            for (size_t j=0;j<left.size();++j)
                if (left[j]==0.125f && right[j]==-0.25f) ++matched;
            if (confirmed && (!duplex || matched>=16384)) {
                if (!duplex) break;
                std::wprintf(L"IN delivered %d expected stereo frames to the track.\n",matched);
                phase=2; applied=false; confirmed=false;
            }
        } else if (confirmed && ++after>400) break;    // leave the peer time to count the track's frames
        std::this_thread::sleep_until(start+std::chrono::microseconds((i+1)*512000000LL/48000));
    }
    confirmed=confirmed && (!duplex || (phase==2 && after>400));
    audio->setProcessing(false);
    SendDlgItemMessageW(dlg,210,BM_CLICK,0,0);
    editor->disconnect(processor); processor->disconnect(editor);
    component->setActive(false); component->terminate();
    return confirmed;
}
#endif
int runEditorTest(int argc,wchar_t** argv) {
    if (argc!=2 && argc!=3) return 1;
    struct LanguagePreferenceGuard {
        HKEY key=nullptr;
        DWORD type=0,disposition=0;
        std::vector<BYTE> previous;
        bool existed=false;
        LanguagePreferenceGuard() {
            if (RegCreateKeyExW(HKEY_CURRENT_USER,timox::scfx::uiLanguageKey,0,nullptr,0,KEY_QUERY_VALUE|KEY_SET_VALUE,nullptr,&key,&disposition)!=ERROR_SUCCESS) return;
            DWORD size=0;
            existed=RegQueryValueExW(key,L"French",nullptr,&type,nullptr,&size)==ERROR_SUCCESS;
            previous.resize(size);
            if (existed) RegQueryValueExW(key,L"French",nullptr,&type,previous.data(),&size);
            RegDeleteValueW(key,L"French");
        }
        ~LanguagePreferenceGuard() {
            if (!key) return;
            if (existed) RegSetValueExW(key,L"French",0,type,previous.data(),static_cast<DWORD>(previous.size()));
            else RegDeleteValueW(key,L"French");
            RegCloseKey(key);
            if (disposition==REG_CREATED_NEW_KEY) RegDeleteKeyW(HKEY_CURRENT_USER,timox::scfx::uiLanguageKey);
        }
    } preference;
    if (!preference.key) return 36;
    auto module=LoadLibraryW(argv[1]);
    if (!module) return 2;
    auto init=reinterpret_cast<bool(*)()>(GetProcAddress(module,"InitDll"));
    auto exit=reinterpret_cast<bool(*)()>(GetProcAddress(module,"ExitDll"));
    auto get=reinterpret_cast<IPluginFactory*(PLUGIN_API*)()>(GetProcAddress(module,"GetPluginFactory"));
    if (!init || !exit || !get || !init()) return 3;
    auto factory=owned(get());
    IEditController* raw=nullptr;
    if (factory->createInstance(timox::scfx::ControllerUid,IEditController::iid,reinterpret_cast<void**>(&raw))!=kResultOk) return 4;
    auto controller=owned(raw);
    auto host=owned(new HostApplication);
    if (controller->initialize(host)!=kResultOk) return 5;
    auto view=owned(controller->createView(ViewType::kEditor));
    HWND parent=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,800,600,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!view || !parent || view->attached(parent,kPlatformTypeHWND)!=kResultOk) return 6;
    auto dlg=FindWindowExW(parent,nullptr,L"#32770",nullptr);
    if (!dlg) return 7;
#ifdef SCFX_DIRECT
    if (!GetDlgItem(dlg,208) || GetWindowTextLengthW(GetDlgItem(dlg,204))<8) return 7;
#else
    // TimoxVasio SC FX: the Direct editor plus the IN/OUT strip, the measure button and the client state.
    if (!GetDlgItem(dlg,208) || GetWindowTextLengthW(GetDlgItem(dlg,204))<8 || !GetDlgItem(dlg,213) ||
        !GetDlgItem(dlg,214) || !GetDlgItem(dlg,215) || !GetDlgItem(dlg,260) || !GetDlgItem(dlg,262)) return 9;
    if (argc==3 && !checkRouter(factory,host,controller,dlg,argv[2])) return 10;
#endif
    // A user preference changes captions immediately without translating editable content.
    auto caption=[&](int id) { wchar_t value[256]{}; GetDlgItemTextW(dlg,id,value,256); return std::wstring(value); };
    auto language=[&](int selected) {
        SendDlgItemMessageW(dlg,274,CB_SETCURSEL,selected,0);
        SendMessageW(dlg,WM_COMMAND,MAKEWPARAM(274,CBN_SELCHANGE),reinterpret_cast<LPARAM>(GetDlgItem(dlg,274)));
    };
    if (!GetDlgItem(dlg,274)) return 30;
    if (caption(270)!=L"Main" || SendDlgItemMessageW(dlg,274,CB_GETCURSEL,0,0)!=0) return 37;
    language(0);
    if (caption(270)!=L"Main" || caption(209)!=L"Evaluate code") return 31;
    SetDlgItemTextW(dlg,204,L"{ |input| input } // Fonction");
    SetDlgItemTextW(dlg,205,L"Notes : Supprimer / Fonction");
    language(1);
    if (caption(270)!=L"Principal" || caption(209)!=L"Évaluer le code" ||
        caption(204)!=L"{ |input| input } // Fonction" || caption(205)!=L"Notes : Supprimer / Fonction") return 32;
    view->removed(); view=nullptr;
    view=owned(controller->createView(ViewType::kEditor));
    if (!view || view->attached(parent,kPlatformTypeHWND)!=kResultOk) return 33;
    dlg=FindWindowExW(parent,nullptr,L"#32770",nullptr);
    if (caption(270)!=L"Principal" || SendDlgItemMessageW(dlg,274,CB_GETCURSEL,0,0)!=1) return 34;
    language(0);
    if (caption(270)!=L"Main") return 35;
    SetDlgItemTextW(dlg,204,L"{ |input| LPF.ar(input, 1800) }");
    SendDlgItemMessageW(dlg,234,BM_CLICK,0,0);
    ListView_SetItemState(GetDlgItem(dlg,239),1,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    wchar_t english[4096]{};
    GetDlgItemTextW(dlg,232,english,4096);
    if (!wcsstr(english,L"Moves the cutoff") || wcsstr(english,L"Déplace")) return 38;
    SendDlgItemMessageW(dlg,233,BM_CLICK,0,0);
    SetDlgItemTextW(dlg,204,L"@range gain 0 1\r\n{ |input, gain| input * gain }");
    SendMessageW(dlg,WM_COMMAND,MAKEWPARAM(204,EN_CHANGE),reinterpret_cast<LPARAM>(GetDlgItem(dlg,204)));
    if (caption(244).find(L"Line 1")==std::wstring::npos) return 39;
    language(1); // Existing functional assertions below exercise the French presentation.
    SendDlgItemMessageW(dlg,275,BM_CLICK,0,0);
    if (!IsWindowVisible(GetDlgItem(dlg,353)) && !(GetWindowLongPtrW(GetDlgItem(dlg,353),GWL_STYLE)&WS_VISIBLE)) return 45;
    if (SendDlgItemMessageW(dlg,353,CB_GETCOUNT,0,0)!=timox::scfx::SourceCount) return 46;
    if (SendDlgItemMessageW(dlg,370,CB_GETCOUNT,0,0)!=9) return 49;
    for(int bus:{1,0}) {
        SendDlgItemMessageW(dlg,370,CB_SETCURSEL,bus,0);
        SendMessageW(dlg,WM_COMMAND,MAKEWPARAM(370,CBN_SELCHANGE),reinterpret_cast<LPARAM>(GetDlgItem(dlg,370)));
        if(SendDlgItemMessageW(dlg,353,CB_GETCURSEL,0,0)!=timox::scfx::Envelope) return 50;
    }
    SendDlgItemMessageW(dlg,353,CB_SETCURSEL,timox::scfx::Sine,0);
    SendMessageW(dlg,WM_COMMAND,MAKEWPARAM(353,CBN_SELCHANGE),reinterpret_cast<LPARAM>(GetDlgItem(dlg,353)));
    SendDlgItemMessageW(dlg,367,BM_CLICK,0,0);
    if (SendDlgItemMessageW(dlg,357,TBM_GETPOS,0,0)!=50) return 47;
    SendDlgItemMessageW(dlg,366,BM_CLICK,0,0);
    if (SendDlgItemMessageW(dlg,353,CB_GETCURSEL,0,0)!=0) return 48;
    SendDlgItemMessageW(dlg,270,BM_CLICK,0,0);
    // Top tabs: each one shows its own controls only; Principal comes back as it was.
    auto visible=[&](int id){return (GetWindowLongPtrW(GetDlgItem(dlg,id),GWL_STYLE)&WS_VISIBLE)!=0;};
    if (!GetDlgItem(dlg,270) || !GetDlgItem(dlg,271) || !GetDlgItem(dlg,272) || !visible(204) || visible(208) || visible(201)) return 20;
    if (!visible(340) || !visible(343) || SendDlgItemMessageW(dlg,340,CB_GETCOUNT,0,0)<2) return 41;
    SendDlgItemMessageW(dlg,340,CB_SETCURSEL,0,0);
    const auto before=caption(204);
    SendDlgItemMessageW(dlg,342,BM_CLICK,0,0);
    if (SendDlgItemMessageW(dlg,340,CB_GETCURSEL,0,0)!=1 || caption(204)!=before) return 42;
    SendDlgItemMessageW(dlg,341,BM_CLICK,0,0);
    if (SendDlgItemMessageW(dlg,340,CB_GETCURSEL,0,0)!=0) return 43;
    SendDlgItemMessageW(dlg,271,BM_CLICK,0,0);
    if (visible(340) || visible(343)) return 44;
    if (!visible(201) || !visible(293) || visible(204) || visible(284)) return 21;
    SendDlgItemMessageW(dlg,281,BM_CLICK,0,0);
    if (!visible(284) || !visible(287) || visible(293)) return 21;
    SendDlgItemMessageW(dlg,272,BM_CLICK,0,0);
    if (!visible(208) || !visible(302) || !visible(207) || visible(201) || visible(284)) return 22;
#ifndef SCFX_DIRECT
    SendDlgItemMessageW(dlg,273,BM_CLICK,0,0);
    if (!visible(260) || !visible(312) || !visible(313) || visible(208) || visible(213)) return 23;
#else
    if (GetDlgItem(dlg,273)) return 23;
#endif
    SendDlgItemMessageW(dlg,270,BM_CLICK,0,0);
    if (!visible(204) || visible(208) || visible(302)) return 24;
    // Fiche DSP: declare an argument, then "Régénérer les variables" rewrites the code.
    SetDlgItemTextW(dlg,204,L"{ |input| input * 0.5 }");
    SendDlgItemMessageW(dlg,234,BM_CLICK,0,0);
    SendDlgItemMessageW(dlg,237,CB_SETCURSEL,1,0);
    SendMessageW(dlg,WM_COMMAND,MAKEWPARAM(237,CBN_SELCHANGE),reinterpret_cast<LPARAM>(GetDlgItem(dlg,237)));
    if (!visible(320) || !visible(332) || visible(239)) return 25;
    SetDlgItemTextW(dlg,322,L"gain"); SetDlgItemTextW(dlg,324,L"0"); SetDlgItemTextW(dlg,326,L"2,5");
    SendDlgItemMessageW(dlg,327,BM_CLICK,0,0);
    SendDlgItemMessageW(dlg,332,BM_CLICK,0,0);
    {
        wchar_t code[256]{};
        GetDlgItemTextW(dlg,204,code,256);
        if (std::wstring(code)!=L"// @range gain 0 2.5\r\n{ |input, gain| input * 0.5 }") return 26;
    }
    SendDlgItemMessageW(dlg,233,BM_CLICK,0,0);
#ifdef SCFX_DIRECT
    SetDlgItemTextW(dlg,204,L"// commentaire\r\n@range gain 0 1\r\n{ |input, gain| input * gain }");
    // WM_SETTEXT on a multiline edit does not send the user-edit EN_CHANGE notification.
    SendMessageW(dlg,WM_COMMAND,MAKEWPARAM(204,EN_CHANGE),reinterpret_cast<LPARAM>(GetDlgItem(dlg,204)));
    wchar_t hint[180]{};
    GetDlgItemTextW(dlg,244,hint,180);
    if (!wcsstr(hint,L"Ligne 2") || !wcsstr(hint,L"// @range")) return 18;
    SetDlgItemTextW(dlg,204,L"// @range cutoff 100 12000\r\n{ |input, volume, cutoff=800|\r\n input * volume\r\n}");
    SendDlgItemMessageW(dlg,209,BM_CLICK,0,0);
    ParameterInfo info{};
    wchar_t label[64]{};
    GetDlgItemTextW(dlg,220,label,64);
    if (std::wstring(label)!=L"volume" || controller->getParameterInfo(2,info)!=kResultOk ||
        info.id!=2 || std::u16string(info.title)!=u"cutoff" ||
        (GetWindowLongPtrW(GetDlgItem(dlg,218),GWL_STYLE)&WS_VISIBLE)) return 11;
    GetDlgItemTextW(dlg,222,label,64);
    if (std::wstring(label)!=L"" || controller->normalizedParamToPlain(2,0.5)!=6050 || controller->getParameterInfo(3,info)!=kResultOk ||
        !(info.flags&ParameterInfo::kIsHidden)) return 11;
    // Six arguments: the pager appears and its second page shows the fifth and sixth sliders.
    SetDlgItemTextW(dlg,204,L"// @range f 2 3\r\n{ |input, a, b, c, d, e, f| input * a }");
    SendDlgItemMessageW(dlg,209,BM_CLICK,0,0);
    if (!(GetWindowLongPtrW(GetDlgItem(dlg,254),GWL_STYLE)&WS_VISIBLE)) return 19;
    SendDlgItemMessageW(dlg,253,BM_CLICK,0,0);
    GetDlgItemTextW(dlg,221,label,64);
    if (std::wstring(label)!=L"f" || (GetWindowLongPtrW(GetDlgItem(dlg,218),GWL_STYLE)&WS_VISIBLE) ||
        controller->getParameterInfo(6,info)!=kResultOk || std::u16string(info.title)!=u"f" ||
        controller->normalizedParamToPlain(6,0.5)!=2.5) return 19;
    SendDlgItemMessageW(dlg,253,BM_CLICK,0,0);
    GetDlgItemTextW(dlg,220,label,64);
    if (std::wstring(label)!=L"a") return 19;
    SetDlgItemTextW(dlg,204,L"{ |input| LPF.ar(input, 1800) }");
    SendDlgItemMessageW(dlg,234,BM_CLICK,0,0);
    wchar_t sheet[4096]{};
    if (ListView_GetItemCount(GetDlgItem(dlg,239))!=2) return 17;
    ListView_SetItemState(GetDlgItem(dlg,239),1,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    GetDlgItemTextW(dlg,232,sheet,4096);
    if (std::wstring(sheet).find(L"Expression : 1800")==std::wstring::npos ||
        std::wstring(sheet).find(L"SCMixer")==std::wstring::npos) {std::fwprintf(stderr,L"Fiche: %ls\n",sheet);return 12;}
    if (SendDlgItemMessageW(dlg,237,CB_GETCOUNT,0,0)!=3) return 15;
    SendDlgItemMessageW(dlg,240,BM_CLICK,0,0);
    GetDlgItemTextW(dlg,232,sheet,4096);
    if (!wcsstr(sheet,L"Cutoff frequency in Hertz.") || !wcsstr(sheet,L"Examples")) return 16;
    SendDlgItemMessageW(dlg,230,BM_CLICK,0,0);
    GetDlgItemTextW(dlg,232,sheet,4096);
    if (std::wstring(sheet).find(L"@range")==std::wstring::npos) return 13;
    SendDlgItemMessageW(dlg,233,BM_CLICK,0,0);
    if (!(GetWindowLongPtrW(GetDlgItem(dlg,204),GWL_STYLE)&WS_VISIBLE)) return 14;
    if (!checkAudio(factory,host,controller,dlg)) return 8;
#endif
    view->removed(); view=nullptr; DestroyWindow(parent);
    controller->terminate(); controller=nullptr;

    host=nullptr; factory=nullptr;
    exit(); FreeLibrary(module);
#ifdef SCFX_DIRECT
    std::puts("VST3 editor loaded with preset text and Start SC control.");
#else
    std::puts("VST3 editor loaded with TimoxVasio track client controls.");
#endif
    return 0;
}

int wmain(int argc,wchar_t** argv) {
    const int result = runEditorTest(argc, argv);
    if (result) std::fprintf(stderr, "Editor test failed: check %d (test/EditorTest.cpp).\n", result);
    return result;
}
