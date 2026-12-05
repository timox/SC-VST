#include "controller.h"
#include "ids.h"
#ifdef SCFX_DIRECT
#include "../direct/DspSheet.h"
#include "../direct/EditorGraphics.h"
#endif
#include "state.h"
#include "public.sdk/source/common/pluginview.h"
#include <commctrl.h>
#include <algorithm>
#include <cstring>
#include <sstream>
#include <cctype>
#include "pluginterfaces/base/ustring.h"
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
namespace timox::scfx {
namespace {
std::wstring wide(const std::string& str) {
    auto size=MultiByteToWideChar(CP_UTF8,0,str.data(),static_cast<int>(str.size()),nullptr,0);
    std::wstring out(size,L'\0');
    if (size) MultiByteToWideChar(CP_UTF8,0,str.data(),static_cast<int>(str.size()),out.data(),size);
    return out;
}
std::string text(HWND dialog,int id) {
    auto control=GetDlgItem(dialog,id);
    std::wstring w(GetWindowTextLengthW(control)+1,L'\0');
    int n=GetWindowTextW(control,w.data(),static_cast<int>(w.size()));
    auto size=WideCharToMultiByte(CP_UTF8,0,w.data(),n,nullptr,0,nullptr,nullptr);
    std::string value(size,'\0');
    if (size) WideCharToMultiByte(CP_UTF8,0,w.data(),n,value.data(),size,nullptr,nullptr);
    return value;
}
class Editor final : public CPluginView {
    IPtr<Controller> ctl;
    HWND panel=nullptr;
    bool filling=false;
    void put(int id,const std::string& value) { SetDlgItemTextW(panel,id,wide(value).c_str()); }
#ifdef SCFX_DIRECT
    int tab=233;
    std::string displayedStatus;
    std::array<std::string,4> units{};
    void refreshModel() {
        ctl->updateMacroNames();
        units={};
        dspSheet(ctl->preset.code,&units);
        showMacros();
    }
    HBRUSH bg=CreateSolidBrush(graphics::background), edit=CreateSolidBrush(graphics::surface);
    HFONT heading=nullptr,mono=nullptr;
    void style() {
        LOGFONTW font{};
        GetObjectW(reinterpret_cast<HFONT>(SendMessageW(panel,WM_GETFONT,0,0)),sizeof(font),&font);
        font.lfWeight=FW_BOLD; font.lfHeight=font.lfHeight*5/4;
        heading=CreateFontIndirectW(&font);
        for (auto id:{250,251,235}) SendDlgItemMessageW(panel,id,WM_SETFONT,reinterpret_cast<WPARAM>(heading),TRUE);
        font.lfWeight=FW_NORMAL; font.lfHeight=font.lfHeight*4/5;
        wcscpy_s(font.lfFaceName,L"Consolas"); mono=CreateFontIndirectW(&font);
        SendDlgItemMessageW(panel,204,WM_SETFONT,reinterpret_cast<WPARAM>(mono),TRUE);
    }
    void page(int next) {
        tab=next;
        if (next==234) put(232,dspSheet(text(panel,204)));
        if (next==230) put(232,
            "PREMIER EFFET\r\nChargez un preset puis cliquez sur Start SC. Modifiez la fonction sur plusieurs lignes, puis cliquez sur Évaluer le code. Dry/Wet dose le signal traité.\r\n\r\n"
            "EXPOSER UNE VARIABLE\r\nLPF.ar(input, 1800) contient une fréquence fixe. Remplacez la formule par :\r\n\r\n"
            "// @range coupure 100 12000\r\n{ |input, coupure| LPF.ar(input, coupure) }\r\n\r\n"
            "Le curseur coupure et son automation vont de 100 à 12000 Hz. Jusqu’à quatre arguments après input peuvent être exposés.\r\n\r\n"
            "BORNER UN RÉSULTAT\r\nPour un délai : demande.clip(0.004, 0.010) garde le résultat entre 4 et 10 ms. Pour une division : // @range diviseur 1 4 exclut zéro.\r\n\r\n"
            "LIRE LA TOILE\r\nChaque axe représente un réglage, dont Dry/Wet. Centre = minimum, bord = maximum. Déplacez un curseur ou relisez une automation pour comparer leurs mouvements. Avec un ou deux axes, les points restent lisibles sur des anneaux.\r\n\r\n"
            "FICHE DSP\r\nLa fiche analyse le texte affiché. Une constante à exposer peut devenir un argument. Un temps maximal de délai ou une fenêtre de PitchShift reste fixé à la création. Les annotations SCMixer décrivent ses modèles de référence.\r\n\r\n"
            "CPU DSP ET UGENS\r\nLe pourcentage indique le temps de rendu de cette instance rapporté à la durée audio, sur environ 250 ms. 100 % consomme tout le temps disponible. Le nombre d’UGens provient du graphe compilé, expansion stéréo comprise. Le tiret indique une mesure indisponible.");
        ShowWindow(GetDlgItem(panel,204),next==233?SW_SHOWNA:SW_HIDE);
        ShowWindow(GetDlgItem(panel,232),next==233?SW_HIDE:SW_SHOWNA);
        for(auto id:{230,233,234}) InvalidateRect(GetDlgItem(panel,id),nullptr,FALSE);
    }
    void draw(const DRAWITEMSTRUCT& d) {
        if (d.CtlID!=231) {
            graphics::button(d,d.CtlID==static_cast<unsigned>(tab) || d.CtlID==209);
            return;
        }
        std::array<std::wstring,5> labels{};
        std::array<double,5> values{};
        unsigned n=0;
        for (unsigned i=0;i<4;++i) if (!ctl->macroNames[i].empty()) {
            labels[n]=wide(ctl->macroNames[i]);values[n++]=ctl->getParamNormalized(i+1);
        }
        labels[n]=L"Dry/Wet";values[n++]=ctl->getParamNormalized(kWet);
        graphics::radar(d,labels,values,n);
    }
    void showMacros() {
        for (unsigned i=0;i<ctl->macroNames.size();++i) {
            put(220+i,ctl->macroNames[i]);
            const auto mode=ctl->macroNames[i].empty()?SW_HIDE:SW_SHOWNA;
            if (mode!=SW_HIDE) {
                std::ostringstream limits;
                limits.precision(4);
                limits<<ctl->normalizedParamToPlain(i+1,ctl->getParamNormalized(i+1))<<"   ["
                      <<ctl->normalizedParamToPlain(i+1,0.)<<" .. "<<ctl->normalizedParamToPlain(i+1,1.)<<"]";
                if (!units[i].empty() && units[i]!="?") limits<<" "<<units[i];
                put(224+i,limits.str());
            }
            ShowWindow(GetDlgItem(panel,224+i),mode);
            ShowWindow(GetDlgItem(panel,220+i),mode);
            ShowWindow(GetDlgItem(panel,216+i),mode);
        }
        InvalidateRect(GetDlgItem(panel,231),nullptr,FALSE);
    }
#endif
    void display() {
        filling=true;
        auto code=ctl->preset.code;
        for (size_t i=0;(i=code.find('\n',i))!=code.npos;++i)
            if (!i || code[i-1]!='\r') {code.insert(i,1,'\r'); ++i;}
        put(201,ctl->preset.name); put(204,code); put(205,ctl->preset.notes);
        CheckDlgButton(panel,207,ctl->preset.automatic?BST_CHECKED:BST_UNCHECKED);
#ifdef SCFX_DIRECT
        refreshModel(); page(tab);
#endif
        filling=false;
    }
    void capture() {
        ctl->preset.name=text(panel,201); auto code=text(panel,204);
        auto previous=ctl->preset.code;
        previous.erase(std::remove(previous.begin(),previous.end(),'\r'),previous.end());
        code.erase(std::remove(code.begin(),code.end(),'\r'),code.end());
        if (code!=previous) ctl->preset.code=std::move(code); ctl->preset.notes=text(panel,205);
        ctl->preset.automatic=IsDlgButtonChecked(panel,207)==BST_CHECKED;
#ifdef SCFX_DIRECT
        for (unsigned i=0;i<ctl->preset.macros.size();++i)
            ctl->preset.macros[i]=static_cast<float>(ctl->getParamNormalized(i+1));
#endif
        ctl->preset.wet=static_cast<float>(ctl->getParamNormalized(kWet));
    }
#ifndef SCFX_DIRECT
    std::string shownPorts;
    std::vector<std::string> keys[2];
    void refreshPorts() {
        if (!keys[0].empty() && shownPorts==ctl->portList) return;
        shownPorts=ctl->portList;
        for (int i=0;i<2;++i) {
            keys[i]={"-"};
            SendDlgItemMessageW(panel,213+i,CB_RESETCONTENT,0,0);
            SendDlgItemMessageW(panel,213+i,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(i?L"Sortie de la piste":L"Entrée de la piste"));
        }
        std::istringstream lines(shownPorts);
        std::string line;
        while (std::getline(lines,line)) {
            const auto first=line.find('\t'), second=line.find('\t',first+1);
            if (first==line.npos || second==line.npos) continue;
            const int i=line.substr(0,first)=="send"?1:0;
            keys[i].push_back(line.substr(first+1,second-first-1));
            SendDlgItemMessageW(panel,213+i,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wide(line.substr(second+1)).c_str()));
        }
        for (int i=0;i<2;++i) {
            auto pos=std::find(keys[i].begin(),keys[i].end(),ctl->routeKeys[i]);
            if (pos==keys[i].end()) {
                keys[i].push_back(ctl->routeKeys[i]);
                SendDlgItemMessageW(panel,213+i,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Port indisponible"));
                pos=keys[i].end()-1;
            }
            SendDlgItemMessageW(panel,213+i,CB_SETCURSEL,pos-keys[i].begin(),0);
        }
    }
#endif
    void list() {
        SendDlgItemMessageW(panel,201,CB_RESETCONTENT,0,0);
        std::error_code ec;
        for (const auto& entry:std::filesystem::directory_iterator(library(),ec)) {
            Preset p;
            if (entry.path().extension()==L".scfx" && loadLocal(entry.path(),p))
                SendDlgItemMessageW(panel,201,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wide(p.name).c_str()));
        }
        display();
    }
    void action(int id) {
#ifndef SCFX_DIRECT
        if (id==212) {ctl->sendMessageID("chain-start"); return;}
        if (id==215) {
            for (int i=0;i<2;++i) {
                auto selected=SendDlgItemMessageW(panel,213+i,CB_GETCURSEL,0,0);
                if (selected<0 || static_cast<size_t>(selected)>=keys[i].size()) return;
                ctl->routeKeys[i]=keys[i][selected];
            }
            ctl->applyRoutes(); return;
        }
#endif
        if (id==210) { ctl->command("stop"); return; }
        capture();
        if (id==203) {
            auto path=presetPath(ctl->preset.name);
            if (path.empty()) {put(211,"Nom de preset invalide.");return;}
            std::filesystem::create_directories(path.parent_path());
            wchar_t tmp[MAX_PATH];
            if (!GetTempFileNameW(path.parent_path().c_str(),L"scf",0,tmp)) throw std::runtime_error("temp");
            auto data=ctl->preset.encode();
            std::ofstream out(tmp,std::ios::binary);
            out.write(data.data(),data.size()); out.close();
            if (!out || !MoveFileExW(tmp,path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
                DeleteFileW(tmp); throw std::runtime_error("write");
            }
            list();
        } else if (id==202) {
            if (!loadLocal(presetPath(ctl->preset.name),ctl->preset)) {put(211,"Preset introuvable.");return;}
            ctl->beginEdit(kWet); ctl->setParamNormalized(kWet,ctl->preset.wet);
            ctl->performEdit(kWet,ctl->preset.wet); ctl->endEdit(kWet);
#ifdef SCFX_DIRECT
            for (unsigned i=0;i<ctl->preset.macros.size();++i) {
                ctl->beginEdit(i+1); ctl->setParamNormalized(i+1,ctl->preset.macros[i]);
                ctl->performEdit(i+1,ctl->preset.macros[i]); ctl->endEdit(i+1);
            }
#endif
            display();
        }
#ifdef SCFX_DIRECT
        if (id==208 || id==209) {refreshModel();}
#endif
        ctl->command(id==208?"start":id==209?"evaluate":"settings");
    }
    static INT_PTR CALLBACK procedure(HWND hwnd,UINT m,WPARAM w,LPARAM l) {
        auto* self=reinterpret_cast<Editor*>(GetWindowLongPtrW(hwnd,DWLP_USER));
        if (m==WM_INITDIALOG) {
            self=reinterpret_cast<Editor*>(l);
            SetWindowLongPtrW(hwnd,DWLP_USER,l);
            self->panel=hwnd;
            SendDlgItemMessageW(hwnd,204,EM_SETLIMITTEXT,16000,0);
            SendDlgItemMessageW(hwnd,205,EM_SETLIMITTEXT,8000,0);
            SendDlgItemMessageW(hwnd,201,CB_LIMITTEXT,80,0);
#ifdef SCFX_DIRECT
            self->style();
#endif
            self->list();
#ifndef SCFX_DIRECT
            self->refreshPorts();
#endif
            SetTimer(hwnd,1,700,nullptr); return TRUE;
        }
        if (!self) return FALSE;
#ifdef SCFX_DIRECT
        if (m==WM_CTLCOLORDLG) return reinterpret_cast<INT_PTR>(self->bg);
        if (m==WM_CTLCOLORSTATIC || m==WM_CTLCOLOREDIT || m==WM_CTLCOLORLISTBOX || m==WM_CTLCOLORBTN) {
            const auto dc=reinterpret_cast<HDC>(w);
            const int id=GetDlgCtrlID(reinterpret_cast<HWND>(l));
            const bool field=m==WM_CTLCOLOREDIT || m==WM_CTLCOLORLISTBOX || id==232 || id==211;
            SetBkColor(dc,field?graphics::surface:graphics::background);
            SetTextColor(dc,id==235 || id==236 || id==250?graphics::accent:graphics::ink);
            return reinterpret_cast<INT_PTR>(field?self->edit:self->bg);
        }
        if (m==WM_DRAWITEM) {self->draw(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;}
        if (m==WM_NOTIFY) {
            auto* nm=reinterpret_cast<NMHDR*>(l);
            if (nm->code==NM_CUSTOMDRAW && (nm->idFrom==206 || (nm->idFrom>=216 && nm->idFrom<=219))) {
                SetWindowLongPtrW(hwnd,DWLP_MSGRESULT,graphics::slider(*reinterpret_cast<NMCUSTOMDRAW*>(l)));return TRUE;
            }
        }
#endif
        if (self->filling) return FALSE;
        try {
            if (m==WM_COMMAND) {
                int id=LOWORD(w);
#ifdef SCFX_DIRECT
                if ((id==230 || id==233 || id==234) && HIWORD(w)==BN_CLICKED) {
                    self->page(id);return TRUE;
                }
#endif
#ifndef SCFX_DIRECT
                if ((id==213 || id==214) && HIWORD(w)==CBN_SELCHANGE) {
                    const int i=id-213;
                    auto selected=SendDlgItemMessageW(hwnd,id,CB_GETCURSEL,0,0);
                    if (selected>=0 && static_cast<size_t>(selected)<self->keys[i].size())
                        self->ctl->routeKeys[i]=self->keys[i][selected];
                    return TRUE;
                }
#endif
                if ((id==202||id==203||id==207||id==208||id==209||id==210||id==212||id==215) && HIWORD(w)==BN_CLICKED)
                    self->action(id);
                else if (((id==204||id==205) && HIWORD(w)==EN_CHANGE) || (id==201 && HIWORD(w)==CBN_EDITCHANGE)) {
                    self->capture(); self->ctl->command("settings");
                }
            } else if (m==WM_HSCROLL) {
                const auto slider=reinterpret_cast<HWND>(l);
                ParamID parameter=kWet;
#ifdef SCFX_DIRECT
                const int id=GetDlgCtrlID(slider);
                if (id>=216 && id<=219) parameter=id-215;
#endif
                auto value=SendMessageW(slider,TBM_GETPOS,0,0)/100.;
                self->ctl->beginEdit(parameter);self->ctl->setParamNormalized(parameter,value);
                self->ctl->performEdit(parameter,value);self->ctl->endEdit(parameter);
#ifdef SCFX_DIRECT
                self->showMacros();
#endif
            } else if (m==WM_TIMER) {
#ifndef SCFX_DIRECT
                if (!SendDlgItemMessageW(hwnd,213,CB_GETDROPPEDSTATE,0,0) && !SendDlgItemMessageW(hwnd,214,CB_GETDROPPEDSTATE,0,0)) {
                    self->ctl->sendMessageID("route-list"); self->refreshPorts();
                }
#endif
                self->ctl->command("status");
#ifdef SCFX_DIRECT
                const auto& status=self->ctl->status;
                if (status!=self->displayedStatus) {
                    const auto first=status.find('\n');
                    const auto second=first==status.npos?status.npos:status.find('\n',first+1);
                    if (second!=status.npos) {
                        self->put(235,status.substr(0,first));
                        self->put(236,status.substr(first+1,second-first-1));
                        const auto diagnostic=status.substr(second+1);
                        if (text(hwnd,211)!=diagnostic) self->put(211,diagnostic);
                    }
                    self->displayedStatus=status;
                }
                self->showMacros();
                for (unsigned i=0;i<4;++i)
                    SendDlgItemMessageW(hwnd,216+i,TBM_SETPOS,TRUE,static_cast<int>(100*self->ctl->getParamNormalized(i+1)+0.5));
#else
                self->put(211,self->ctl->status);
#endif
                SendDlgItemMessageW(hwnd,206,TBM_SETPOS,TRUE,static_cast<int>(100*self->ctl->getParamNormalized(kWet)+0.5));
            }
        } catch (const std::exception&) {self->put(211,"Erreur de lecture ou d’écriture du preset.");}
        return FALSE;
    }
public:
#ifdef SCFX_DIRECT
    ~Editor() override {DeleteObject(bg); DeleteObject(edit); DeleteObject(heading); DeleteObject(mono);}
#endif
    explicit Editor(Controller* c):ctl(c) { rect={0,0,650,450}; }
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
        return type && !std::strcmp(type,kPlatformTypeHWND)?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent,FIDString type) override {
        if (isPlatformTypeSupported(type)!=kResultTrue || !parent) return kResultFalse;
        HMODULE module=nullptr;
        static const int anchor=0;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&anchor),&module);
        INITCOMMONCONTROLSEX init{sizeof(init),ICC_BAR_CLASSES};InitCommonControlsEx(&init);
        if (!CreateDialogParamW(module,MAKEINTRESOURCEW(101),static_cast<HWND>(parent),procedure,reinterpret_cast<LPARAM>(this))) return kResultFalse;
        RECT r{};GetWindowRect(panel,&r);rect={0,0,r.right-r.left,r.bottom-r.top};
        if (plugFrame) plugFrame->resizeView(this,&rect);
        return CPluginView::attached(parent,type);
    }
    tresult PLUGIN_API removed() override {
        if (panel) {capture();ctl->command("settings");DestroyWindow(panel);panel=nullptr;}
        return CPluginView::removed();
    }
};
}
#ifdef SCFX_DIRECT
void Controller::updateMacroNames() {
    auto names=argumentLabels(preset.code);
    MacroRanges ranges;
    try { ranges=macroRanges(preset.code,names); }
    catch (const std::invalid_argument& error) {status=error.what(); return;}
    bool changed=names!=macroNames;
    macroNames=std::move(names);
    for (unsigned i=0;i<macroNames.size();++i) {
        const auto title=macroTitle(i);
        if (auto* p=parameters.getParameter(i+1)) {
            auto* range=static_cast<RangeParameter*>(p);
            changed|=range->getMin()!=ranges[i][0] || range->getMax()!=ranges[i][1];
            range->setMin(ranges[i][0]); range->setMax(ranges[i][1]);
            auto& info=p->getInfo();
            info.flags=macroNames[i].empty()?ParameterInfo::kIsHidden|ParameterInfo::kIsReadOnly:ParameterInfo::kCanAutomate;
            UString(info.title,128).fromAscii(title.c_str());
            UString(info.shortTitle,128).fromAscii(title.c_str());
        }
    }
    if (changed && componentHandler) componentHandler->restartComponent(kParamTitlesChanged);
}
#endif
tresult PLUGIN_API Controller::initialize(FUnknown* host) {
    auto result=EditController::initialize(host);
    if (result==kResultOk) parameters.addParameter(STR16("Dry/Wet"),nullptr,0,1.,ParameterInfo::kCanAutomate,kWet);
#ifdef SCFX_DIRECT
    if (result==kResultOk) {
        const TChar* names[]={STR16("Macro 1"),STR16("Macro 2"),STR16("Macro 3"),STR16("Macro 4")};
        for (unsigned i=0;i<4;++i) parameters.addParameter(new RangeParameter(names[i],i+1,nullptr,0.,1.,0.,0,ParameterInfo::kIsHidden|ParameterInfo::kIsReadOnly));
    }
#endif
    return result;
}
tresult PLUGIN_API Controller::setComponentState(IBStream* stream) {
    if (!readState(stream,preset)) return kResultFalse;
#ifndef SCFX_DIRECT
    bool routing;
    std::string value;
    readRouting(stream,routing,value);
    const auto split=value.find('\n');
    routeKeys[0]=value.substr(0,split); routeKeys[1]=value.substr(split+1);
#endif
#ifdef SCFX_DIRECT
    updateMacroNames();
    for (unsigned i=0;i<preset.macros.size();++i) setParamNormalized(i+1,preset.macros[i]);
#endif
    return setParamNormalized(kWet,preset.wet);
}
IPlugView* PLUGIN_API Controller::createView(FIDString view) {
    return view && !std::strcmp(view,ViewType::kEditor)?new Editor(this):nullptr;
}
#ifdef SCFX_DIRECT
tresult PLUGIN_API Controller::notify(IMessage* msg) {
    if (msg && msg->getMessageID() && !std::strcmp(msg->getMessageID(),"direct-status")) {
        const void* data=nullptr; uint32 size=0;
        if (msg->getAttributes()->getBinary("text",data,size)!=kResultOk || !data || size>16384) return kResultFalse;
        status.assign(static_cast<const char*>(data),size);return kResultOk;
    }
    return EditController::notify(msg);
}
#else
tresult PLUGIN_API Controller::notify(IMessage* msg) {
    if (msg && msg->getMessageID() && !std::strcmp(msg->getMessageID(),"route-ports")) {
        const void* data=nullptr; uint32 size=0;
        if (msg->getAttributes()->getBinary("ports",data,size)!=kResultOk || !data || !size) return kResultFalse;
        portList.assign(static_cast<const char*>(data),size-1);
        return kResultOk;
    }
    return EditController::notify(msg);
}
void Controller::applyRoutes() {
    auto msg=owned(allocateMessage());
    if (!msg) return;
    auto value=routeKeys[0]+"\n"+routeKeys[1];
    msg->setMessageID("route-apply");
    msg->getAttributes()->setBinary("selection",value.data(),static_cast<uint32>(value.size()));
    sendMessage(msg);
    FUnknownPtr<IComponentHandler2> extended(componentHandler);
    if (extended) extended->setDirty(true);
}
#endif
void Controller::command(const char* action) {
    if (!std::strcmp(action,"status") || !std::strcmp(action,"stop")) {sendMessageID(action);return;}
    auto msg=owned(allocateMessage());
    if (!msg) return;
    auto bytes=preset.encode();
    msg->setMessageID(action);msg->getAttributes()->setBinary("preset",bytes.data(),static_cast<uint32>(bytes.size()));
    sendMessage(msg);
    if (componentHandler) {
        FUnknownPtr<IComponentHandler2> extended(componentHandler);
        if (extended) extended->setDirty(true);
    }
}
}
