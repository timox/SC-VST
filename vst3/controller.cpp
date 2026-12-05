#include "controller.h"
#include "ids.h"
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
    void showMacros() {
        for (unsigned i=0;i<ctl->macroNames.size();++i) {
            const auto& name=ctl->macroNames[i];
            put(220+i,name);
            const auto visibility=name.empty()?SW_HIDE:SW_SHOWNA;
            ShowWindow(GetDlgItem(panel,220+i),visibility);
            ShowWindow(GetDlgItem(panel,216+i),visibility);
        }
    }
#endif
    void display() {
        filling=true;
        put(201,ctl->preset.name); put(204,ctl->preset.code); put(205,ctl->preset.notes);
        CheckDlgButton(panel,207,ctl->preset.automatic?BST_CHECKED:BST_UNCHECKED);
#ifdef SCFX_DIRECT
        ctl->updateMacroNames(); showMacros();
#endif
        filling=false;
    }
    void capture() {
        ctl->preset.name=text(panel,201); ctl->preset.code=text(panel,204); ctl->preset.notes=text(panel,205);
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
        if (id==208 || id==209) {ctl->updateMacroNames(); showMacros();}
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
            self->list();
#ifndef SCFX_DIRECT
            self->refreshPorts();
#endif
            SetTimer(hwnd,1,700,nullptr); return TRUE;
        }
        if (!self || self->filling) return FALSE;
        try {
            if (m==WM_COMMAND) {
                int id=LOWORD(w);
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
            } else if (m==WM_TIMER) {
#ifndef SCFX_DIRECT
                if (!SendDlgItemMessageW(hwnd,213,CB_GETDROPPEDSTATE,0,0) && !SendDlgItemMessageW(hwnd,214,CB_GETDROPPEDSTATE,0,0)) {
                    self->ctl->sendMessageID("route-list"); self->refreshPorts();
                }
#endif
                self->ctl->command("status");
                self->put(211,self->ctl->status);
#ifdef SCFX_DIRECT
                for (unsigned i=0;i<4;++i)
                    SendDlgItemMessageW(hwnd,216+i,TBM_SETPOS,TRUE,static_cast<int>(100*self->ctl->getParamNormalized(i+1)+0.5));
#endif
                SendDlgItemMessageW(hwnd,206,TBM_SETPOS,TRUE,static_cast<int>(100*self->ctl->getParamNormalized(kWet)+0.5));
            }
        } catch (const std::exception&) {self->put(211,"Erreur de lecture ou d’écriture du preset.");}
        return FALSE;
    }
public:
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
// Inspect only the outer function declaration. Reading a project must never execute its SC code.
static std::array<std::string,4> argumentLabels(std::string_view code) {
    std::array<std::string,4> names{};
    size_t pos=0;
    auto skip=[&] {
        while (pos<code.size()) {
            if (std::isspace(static_cast<unsigned char>(code[pos]))) {++pos; continue;}
            if (code.substr(pos,2)=="//") {pos=code.find('\n',pos); continue;}
            if (code.substr(pos,2)=="/*") {
                auto end=code.find("*/",pos+2);
                pos=end==code.npos?code.size():end+2; continue;
            }
            break;
        }
    };
    skip();
    if (pos>=code.size() || code[pos++]!='{') return {};
    skip();
    if (pos>=code.size()) return {};
    const bool bars=code[pos]=='|';
    if (bars) ++pos;
    else if (code.substr(pos,3)=="arg" && pos+3<code.size() &&
             std::isspace(static_cast<unsigned char>(code[pos+3]))) pos+=3;
    else return {};
    for (unsigned index=0; index<=names.size(); ++index) {
        skip();
        const auto start=pos;
        if (pos>=code.size() || !std::isalpha(static_cast<unsigned char>(code[pos]))) return {};
        while (pos<code.size() && (std::isalnum(static_cast<unsigned char>(code[pos])) || code[pos]=='_')) ++pos;
        if (index) names[index-1]=std::string(code.substr(start,pos-start));
        skip();
        if (pos<code.size() && code[pos]=='=') {
            int depth=0;
            char quote=0;
            while (++pos<code.size()) {
                const char ch=code[pos];
                if (quote) {
                    if (ch=='\\' && pos+1<code.size()) ++pos;
                    else if (ch==quote) quote=0;
                } else if (ch=='"' || ch=='\'') quote=ch;
                else if (ch=='(' || ch=='[' || ch=='{') ++depth;
                else if (ch==')' || ch==']' || ch=='}') --depth;
                else if (!depth && (ch==',' || ch==(bars?'|':';'))) break;
            }
        }
        if (pos>=code.size()) return {};
        if (code[pos]==(bars?'|':';')) break;
        if (code[pos++]!=',') return {};
    }
    return names;
}
void Controller::updateMacroNames() {
    auto names=argumentLabels(preset.code);
    if (names==macroNames) return;
    macroNames=std::move(names);
    for (unsigned i=0;i<macroNames.size();++i) {
        const auto title=macroNames[i].empty()?"Libre "+std::to_string(i+1):macroNames[i];
        if (auto* p=parameters.getParameter(i+1)) {
            auto& info=p->getInfo();
            UString(info.title,128).fromAscii(title.c_str());
            UString(info.shortTitle,128).fromAscii(title.c_str());
        }
    }
    if (componentHandler) componentHandler->restartComponent(kParamTitlesChanged);
}
#endif
tresult PLUGIN_API Controller::initialize(FUnknown* host) {
    auto result=EditController::initialize(host);
    if (result==kResultOk) parameters.addParameter(STR16("Dry/Wet"),nullptr,0,1.,ParameterInfo::kCanAutomate,kWet);
#ifdef SCFX_DIRECT
    if (result==kResultOk) {
        const TChar* names[]={STR16("Libre 1"),STR16("Libre 2"),STR16("Libre 3"),STR16("Libre 4")};
        for (unsigned i=0;i<4;++i) parameters.addParameter(names[i],nullptr,0,0.,ParameterInfo::kCanAutomate,i+1);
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
#ifndef SCFX_DIRECT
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
