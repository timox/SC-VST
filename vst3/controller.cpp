#include "../dsp/AnalyzerBus.h"
#include "controller.h"
#include "ids.h"
#ifdef __linux__
#include "../linux/Editor.h"
#else
#if SCFX_EMBEDDED_SC
#include "../direct/DspSheet.h"
#include "../direct/EditorGraphics.h"
#include "../direct/Declarations.h"
#endif
#include "PresetNames.h"
#include "../session/Log.h"
#include <uxtheme.h>
#include <shellapi.h>
#include <atomic>
#if SCFX_ROUTING
#include "../session/VasioQuery.h"
#include "../session/VasioOverview.h"
#include <mutex>
#include <thread>
#include <condition_variable>
#endif
#include "state.h"
#include "../dsp/ScDsp.h"
#include "LanguagePreference.h"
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
    bool french=readUiFrench();
    std::string tr(std::string_view value) const {return uiText(value,french);}
    void testDescription() {
        put(303,tr("Signal de test : remplace la fonction par une sinusoïde de 440 Hz à −20 dBFS, compilée par sclang puis jouée "
            "par le scsynth intégré. Le preset n’est pas modifié ; Arrêter le test recompile la fonction si SC était démarré. "
            "Dry/Wet s’applique : à 0, le test est inaudible.")
#if SCFX_ROUTING
            + tr(" Avec OUT sur un port TimoxVasio, le test sort sur ce port.")
#endif
            );
    }
    void languageCaptions() {
        const bool previous=filling; filling=true;
        for (const auto& caption:uiCaptions) put(caption.id,tr(caption.fr));
        testDescription();
        put(302,tr(testing?"Arrêter le test":"Signal de test 440 Hz"));
        SendDlgItemMessageW(panel,274,CB_SETCURSEL,french?1:0,0);
        for (int id:{239,320}) {
            const char* main[]={"Appel / origine","Argument","Accès"};
            const char* declared[]={"Argument","Minimum","Maximum","Unité (déduite)"};
            for (int i=0;i<(id==239?3:4);++i) {
                auto title=wide(tr(id==239?main[i]:declared[i]));
                LVCOLUMNW column{};column.mask=LVCF_TEXT;column.pszText=title.data();
                SendDlgItemMessageW(panel,id,LVM_SETCOLUMNW,i,reinterpret_cast<LPARAM>(&column));
            }
        }
        filling=previous;
    }
    void changeLanguage() {
        const auto selected=SendDlgItemMessageW(panel,274,CB_GETCURSEL,0,0);
        if (selected!=0 && selected!=1) return;
        if (!saveUiFrench(selected==1)) {
            SendDlgItemMessageW(panel,274,CB_SETCURSEL,french?1:0,0);
            MessageBoxW(panel,french?L"Impossible de mémoriser la langue.":L"Cannot save the language preference.",L"SC FX",MB_OK|MB_ICONERROR);
            return;
        }
        // Do not reload a preset or recreate the editor: unsaved text stays in place.
        french=selected==1; languageCaptions();
        displayedStatus.clear();
        if (top==0) {
            const auto help=SendDlgItemMessageW(panel,237,CB_GETCURSEL,0,0);
            page(tab);
            if (tab==234 && help>=0) {
                SendDlgItemMessageW(panel,237,CB_SETCURSEL,help,0);
                readHelpPage(true);
            }
        } else if (top==1) {
            if (!managing) presetInfo();
            else if (const auto* selected=managed()) {
                Preset preset;
                if (selected->read(preset)) put(294,summary(preset));
            }
        } else if (top==2) scReport();
        else if(top==4) modulationPage();
        pendingDelete.clear(); put(292,"");
#if SCFX_ROUTING
        keys[0].clear();keys[1].clear();refreshPorts();
        {std::lock_guard<std::mutex> lock(overviewMutex); overviewFresh=true;}
        showOverview();
#endif
        InvalidateRect(panel,nullptr,TRUE);
    }
    void put(int id,const std::string& value) { SetDlgItemTextW(panel,id,wide(value).c_str()); }
    void putIfChanged(int id,const std::string& value) { if (text(panel,id)!=value) put(id,value); }
    void show(int id,bool on) { ShowWindow(GetDlgItem(panel,id),on?SW_SHOWNA:SW_HIDE); }
    // Top tab: 0 Principal, 1 Presets, 2 SC, 3 TimoxVasio (TimoxVasio SC FX only).
    std::atomic<int> top{0};
    void showP(int id,bool on) { show(id,on && top==0); }
    static constexpr int principalIds[]={340,341,342,343,230,233,234,209,245,206,251,231,235
#if SCFX_ROUTING
        ,263,264,266,213,214,215,265
#endif
    };
    static constexpr int dynamicIds[]={204,232,237,238,211,242,205,243,244,239,240,241,216,217,218,219,220,221,222,223,224,225,226,227,
        252,253,254,320,321,322,323,324,325,326,327,328,329,330,331,332,333};
    static constexpr int presetIds[]={280,201,202,203,281};
    static constexpr int presetManageIds[]={282,283,284,285,286,287,288,289,290,291,292,294};
    static constexpr int scIds[]={300,301,208,210,302,304,207,303};
#if SCFX_ROUTING
    static constexpr int vasioIds[]={310,311,315,312,316,262,260,313,314,317};
#endif
    bool managing=false, scLive=false, testing=false;
    std::string scState, scMeter, scMessage;
    AnalyzerBus monitor;
    unsigned target=0;
    void switchTop(int next) {
        for(int id=350;id<=370;++id) show(id,next==4);
        for(int id=400;id<=416;++id) show(id,false);
        for(int id=430;id<=445;++id) show(id,next==4);
        if(next==4) SetTimer(panel,2,65,nullptr); else KillTimer(panel,2);
        top=next;
        for (int id:principalIds) show(id,false);
        for (int id:dynamicIds) show(id,false);
        for (int id:presetIds) show(id,next==1);
        for (int id:presetManageIds) show(id,next==1 && managing);
        show(293,next==1 && !managing);
        for (int id:scIds) show(id,next==2);
#if SCFX_ROUTING
        for (int id:vasioIds) show(id,next==3);
        if (next==3) {requestOverview(); ctl->sendMessageID("route-refresh");}
#endif
        if (next==0) {
            for (int id:principalIds) show(id,true);
#if SCFX_EMBEDDED_SC
            page(tab); showMacros();
#endif
        }
        if (next==1) {if (managing) fillManager(ctl->preset.name); else presetInfo();}
        if (next==2) scReport();
        if (next==4) modulationPage();
        InvalidateRect(GetDlgItem(panel,275),nullptr,FALSE);
        for (int id=270;id<=273;++id) InvalidateRect(GetDlgItem(panel,id),nullptr,FALSE);
    }
    // ---- Presets
    struct Stored {
        std::string name;
        std::filesystem::path path;
        const DictionaryEffect* builtin=nullptr;
        bool read(Preset& p) const {
            if (!builtin) return loadLocal(path,p);
            p=builtin->preset();
            return true;
        }
    };
    std::vector<Stored> stored;
    std::vector<std::string> shownNames;
    std::string pendingDelete;
    void scan() {
        stored.clear();
        std::error_code ec;
        for (const auto& entry:std::filesystem::directory_iterator(library(),ec)) {
            Preset p;
            if (entry.path().extension()==L".scfx" && loadLocal(entry.path(),p)) stored.push_back({p.name,entry.path()});
        }
        for (const auto& effect:scDspEffects())
            if (!find(effect.name)) stored.push_back({effect.name,{},&effect});
    }
    const Stored* find(const std::string& name) const {
        for (const auto& s:stored) if (s.name==name) return &s;
        return nullptr;
    }
    std::string summary(const Preset& p) const {
        std::ostringstream out;
        out<<p.name<<"\r\n\r\n";
#if SCFX_EMBEDDED_SC
        const auto args=declarations(p.code);
        out<<"Arguments : "<<(args.empty()?tr("aucun"):"");
        for (size_t i=0;i<args.size();++i)
            out<<(i?", ":"")<<args[i].name<<" ["<<number(args[i].min)<<" .. "<<number(args[i].max)<<"]";
        out<<"\r\n";
#endif
        out<<tr("Lancer SC au chargement : ")<<(p.automatic?tr("oui"):tr("non"))<<"\r\nDry/Wet : "<<static_cast<int>(p.wet*100+0.5f)<<" %\r\n";
        if (!p.notes.empty()) out<<tr("\r\nNotes d’écoute :\r\n")<<p.notes<<"\r\n";
        auto code=p.code;
        for (size_t i=0;(i=code.find('\n',i))!=code.npos;++i) if (!i || code[i-1]!='\r') {code.insert(i,1,'\r'); ++i;}
        out<<tr("\r\nFonction :\r\n")<<code;
        return out.str();
    }
    void presetInfo() {
        scan();
        put(293,tr("Preset en cours\r\n")+summary(ctl->preset)+"\r\n\r\n"+std::to_string(stored.size())+
            tr(" preset(s) enregistré(s). Gérer… permet de rechercher, sauver, dupliquer, renommer et supprimer."));
    }
    void fillManager(const std::string& select) {
        scan();
        std::vector<std::string> names;
        for (const auto& s:stored) names.push_back(s.name);
        shownNames=filterNames(names,text(panel,283));
        HWND box=GetDlgItem(panel,284);
        SendMessageW(box,LB_RESETCONTENT,0,0);
        int index=-1;
        for (size_t i=0;i<shownNames.size();++i) {
            SendMessageW(box,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(wide(shownNames[i]).c_str()));
            if (shownNames[i]==select) index=static_cast<int>(i);
        }
        SendMessageW(box,LB_SETCURSEL,index,0);
        readManaged();
    }
    const Stored* managed() const {
        const auto i=SendDlgItemMessageW(panel,284,LB_GETCURSEL,0,0);
        return i>=0 && static_cast<size_t>(i)<shownNames.size()?find(shownNames[i]):nullptr;
    }
    void readManaged() {
        pendingDelete.clear(); put(290,tr("Supprimer"));
        const auto* s=managed();
        Preset p;
        if (s && s->read(p)) {put(286,s->name); put(294,summary(p));}
        else put(294,stored.empty()?tr("Aucun preset enregistré."):tr("Sélectionnez un preset."));
    }
    void write(const Preset& preset,bool replace=true) {
        auto path=presetPath(preset.name);
        if (path.empty()) throw std::invalid_argument("name");
        std::filesystem::create_directories(path.parent_path());
        wchar_t tmp[MAX_PATH];
        if (!GetTempFileNameW(path.parent_path().c_str(),L"scf",0,tmp)) throw std::runtime_error("temp");
        auto data=preset.encode();
        std::ofstream out(tmp,std::ios::binary);
        out.write(data.data(),data.size()); out.close();
        if (!out || !MoveFileExW(tmp,path.c_str(),(replace?MOVEFILE_REPLACE_EXISTING:0)|MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(tmp); throw std::runtime_error("write");
        }
    }
    void manage(int id) {
        const auto name=text(panel,286);
        const auto* s=managed();
        if (id==291) {
            std::error_code ec; std::filesystem::create_directories(library(),ec);
            ShellExecuteW(nullptr,L"open",library().c_str(),nullptr,nullptr,SW_SHOWNORMAL); return;
        }
        if ((id==287 && scDspByName(name)) || ((id==289 || id==290) && s && s->builtin)) {
            put(292,tr("SC-DSP : dupliquez ce preset pour le modifier.")); return;
        }
        if (id==287) {
            if (!validName(name)) {put(292,tr("Nom invalide : 80 caractères au plus, sans < > : \" / \\ | ? *."));return;}
            capture(); ctl->preset.name=name; write(ctl->preset); list(); fillManager(name);
            put(292,"« "+name+tr(" » sauvé avec l’état actuel.")); return;
        }
        if (!s) {put(292,tr("Sélectionnez un preset dans la liste."));return;}
        Preset p;
        if (!s->read(p)) {put(292,tr("Lecture impossible : ")+s->name);return;}
        if (id==288) {
            std::vector<std::string> names;
            for (const auto& e:stored) names.push_back(e.name);
            p.name=copyName(s->name,names,french);
            if (p.name.empty() || !validName(p.name)) {put(292,tr("Aucun nom de copie disponible."));return;}
            write(p,false); fillManager(p.name); put(292,tr("Copie créée : « ")+p.name+" »."); return;
        }
        if (id==289) {
            if (!validName(name)) {put(292,tr("Nom invalide."));return;}
            if (name==s->name) {put(292,tr("Saisissez le nouveau nom dans le champ Nom."));return;}
            if (find(name) || std::filesystem::exists(presetPath(name))) {put(292,"« "+name+tr(" » existe déjà."));return;}
            const auto old=s->name; const auto oldPath=s->path;
            p.name=name; write(p,false);
            if (!DeleteFileW(oldPath.c_str())) {
                list(); fillManager(name); put(292,tr("Copie créée. Le fichier d’origine est toujours présent.")); return;
            }
            if (ctl->preset.name==old) ctl->preset.name=name;
            list(); fillManager(name); put(292,"« "+old+tr(" » renommé en « ")+name+" »."); return;
        }
        if (id==290) {
            if (pendingDelete!=s->name) {
                pendingDelete=s->name; put(290,tr("Confirmer"));
                put(292,tr("Cliquez sur Confirmer pour envoyer « ")+s->name+tr(" » à la corbeille."));return;
            }
            std::wstring from=s->path.wstring(); from.push_back(L'\0');
            SHFILEOPSTRUCTW op{}; op.wFunc=FO_DELETE; op.pFrom=from.c_str();
            op.fFlags=FOF_ALLOWUNDO|FOF_NOCONFIRMATION|FOF_SILENT|FOF_NOERRORUI;
            const auto name=s->name;
            const bool ok=!SHFileOperationW(&op) && !op.fAnyOperationsAborted;
            list(); fillManager({});
            put(292,ok?"« "+name+tr(" » envoyé à la corbeille."):tr("Suppression impossible : ")+name); return;
        }
    }
    // ---- SC
    void scReport() {
        std::ostringstream out;
        PWSTR known=nullptr;
        std::filesystem::path root;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramFiles,0,nullptr,&known))) {root=std::filesystem::path(known)/L"SuperCollider-3.14.1"; CoTaskMemFree(known);}
        std::error_code ec;
        const bool installed=!root.empty() && std::filesystem::is_regular_file(root/L"sclang.exe",ec) && std::filesystem::is_directory(root/L"plugins",ec);
        out<<tr("Lien avec ce VST : ")<<(scLive?tr("actif. Un graphe SC compilé traite le son de cette instance."):
            tr("aucun graphe SC actif (arrêté, compilation en cours, échec ou attente de l’hôte)."))<<"\r\n";
        out<<tr("État : ")<<(scState.empty()?"—":tr(scState))<<tr("\r\nCharge : ")<<(scMeter.empty()?"—":scMeter)<<"\r\n\r\n";
        out<<"Installation : "<<(installed?tr("SuperCollider 3.14.1 trouvé (")+root.u8string()+").":
            tr("SuperCollider 3.14.1 x64 introuvable dans Program Files : la fonction ne peut pas être compilée."))<<"\r\n";
        out<<tr("Moteur : scsynth est intégré au plug-in (libscsynth, dans le processus de l’hôte). Aucun scsynth.exe n’est lancé ; "
             "sclang.exe ne tourne que le temps d’une compilation.\r\n");
        if (!scMessage.empty()) out<<tr("\r\nDernier message :\r\n")<<uiDiagnostic(scMessage,french);
        putIfChanged(301,out.str());
    }
#if SCFX_EMBEDDED_SC
    int tab=233;
    std::string displayedStatus;
    MacroNames units{};
    // Four slider rows (216-219, labels 220-223, values 224-227) show one page of the macro pool.
    unsigned macroPage=0;
    unsigned slotMacro(unsigned slot) const {return macroPage*kMacroSlots+slot;}
    unsigned namedMacros() const {
        unsigned n=0;
        for (const auto& name:ctl->macroNames) if (!name.empty()) ++n;
        return n;
    }
    unsigned macroPages() const {return std::max(1u,(namedMacros()+kMacroSlots-1)/kMacroSlots);}
    void syncSliders() {
        for (unsigned s=0;s<kMacroSlots;++s) {
            const auto i=slotMacro(s);
            if (i<kMacroCount)
                SendDlgItemMessageW(panel,216+s,TBM_SETPOS,TRUE,static_cast<int>(100*ctl->getParamNormalized(i+1)+0.5));
        }
    }
    void turnPage(int step) {
        const int pages=static_cast<int>(macroPages());
        macroPage=static_cast<unsigned>(((static_cast<int>(macroPage)+step)%pages+pages)%pages);
        showMacros(); syncSliders();
    }
    void checkAnnotations() {
        const auto& code=ctl->preset.code;
        try {
            macroRanges(code,argumentLabels(code),french);
            put(244,tr("Ctrl+Entrée : évaluer la fonction   ·   Voir Syntaxe du VST"));
        } catch (const std::invalid_argument& error) {
            put(244,error.what());
        }
    }
    static LRESULT CALLBACK codeKeys(HWND hwnd,UINT msg,WPARAM key,LPARAM data,UINT_PTR,DWORD_PTR) {
        if (msg==WM_CHAR && (GetKeyState(VK_CONTROL)&0x8000)) {
            if (key==1) { SendMessageW(hwnd,EM_SETSEL,0,-1); return 0; }
            if (key==10 || key==13) {
                SendDlgItemMessageW(GetParent(hwnd),209,BM_CLICK,0,0);
                return 0;
            }
        }
        return DefSubclassProc(hwnd,msg,key,data);
    }
    void refreshModel() {
        ctl->updateMacroNames();
        units={};
        dspSheet(ctl->preset.code,&units);
        showMacros();
    }
    HBRUSH bg=CreateSolidBrush(graphics::background), edit=CreateSolidBrush(graphics::surface);
    HFONT heading=nullptr,mono=nullptr;
    void style() {
        SetWindowSubclass(GetDlgItem(panel,204),codeKeys,1,0);
        HWND list=GetDlgItem(panel,239);
        ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_LABELTIP);
        ListView_SetBkColor(list,graphics::surface);ListView_SetTextBkColor(list,graphics::surface);ListView_SetTextColor(list,graphics::ink);
        const std::wstring titles[]={wide(tr("Appel / origine")).c_str(),L"Argument",wide(tr("Accès")).c_str()};
        const int widths[]={88,86,92};
        for(int i=0;i<3;++i) {
            RECT w{0,0,widths[i],0};MapDialogRect(panel,&w);
            LVCOLUMNW col{};col.mask=LVCF_WIDTH|LVCF_TEXT;col.cx=w.right;col.pszText=const_cast<wchar_t*>(titles[i].c_str());
            SendMessageW(list,LVM_INSERTCOLUMNW,i,reinterpret_cast<LPARAM>(&col));
        }
        LOGFONTW font{};
        GetObjectW(reinterpret_cast<HFONT>(SendMessageW(panel,WM_GETFONT,0,0)),sizeof(font),&font);
        font.lfWeight=FW_BOLD; font.lfHeight=font.lfHeight*5/4;
        heading=CreateFontIndirectW(&font);
        for (auto id:{250,251,235,300,310,350,351,364}) SendDlgItemMessageW(panel,id,WM_SETFONT,reinterpret_cast<WPARAM>(heading),TRUE);
        // Themed drop-down lists and check boxes ignore WM_CTLCOLOR* and stay light on the dark panel
        // (the white IN/OUT selectors): they are drawn unthemed, with the panel colours.
        for (auto id:{201,207,213,214,237,274,340,353,361,370}) if (auto h=GetDlgItem(panel,id)) SetWindowTheme(h,L"",L"");
        HWND declaredList=GetDlgItem(panel,320);
        ListView_SetExtendedListViewStyle(declaredList,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
        ListView_SetBkColor(declaredList,graphics::surface);ListView_SetTextBkColor(declaredList,graphics::surface);ListView_SetTextColor(declaredList,graphics::ink);
        const std::wstring declaredTitles[]={L"Argument",L"Minimum",L"Maximum",wide(tr("Unité (déduite)")).c_str()};
        const int declaredWidths[]={84,58,58,72};
        for(int i=0;i<4;++i) {
            RECT w{0,0,declaredWidths[i],0};MapDialogRect(panel,&w);
            LVCOLUMNW col{};col.mask=LVCF_WIDTH|LVCF_TEXT;col.cx=w.right;col.pszText=const_cast<wchar_t*>(declaredTitles[i].c_str());
            SendMessageW(declaredList,LVM_INSERTCOLUMNW,i,reinterpret_cast<LPARAM>(&col));
        }
        testDescription();
        font.lfWeight=FW_NORMAL; font.lfHeight=font.lfHeight*4/5;
        wcscpy_s(font.lfFaceName,L"Consolas"); mono=CreateFontIndirectW(&font);
        SendDlgItemMessageW(panel,204,WM_SETFONT,reinterpret_cast<WPARAM>(mono),TRUE);
    }
    std::vector<std::string> helpClasses;
    std::string sheet;
    std::vector<DspArgument> rows;
    std::vector<std::string> selectedControls;
    void readArgument() {
        const int index=ListView_GetNextItem(GetDlgItem(panel,239),-1,LVNI_SELECTED);
        const bool valid=index>=0 && static_cast<size_t>(index)<rows.size();
        selectedControls=valid?rows[index].controls:std::vector<std::string>{};
        for (int id=220;id<224;++id) InvalidateRect(GetDlgItem(panel,id),nullptr,TRUE);
        EnableWindow(GetDlgItem(panel,240),valid && !rows[index].scClass.empty());
        if (!valid) {put(232,rows.empty()?sheet:tr("Sélectionnez un argument dans le tableau."));return;}
        const auto& row=rows[index];
        std::ostringstream info;
        info<<tr(row.call)<<"  /  "<<row.name<<"   ·   "<<tr(row.access)<<"\r\nExpression : "<<row.expression<<"\r\n";
        if (!row.controls.empty()) {
            info<<tr("Commandes liées : ");
            for (size_t i=0;i<row.controls.size();++i) info<<(i?", ":"")<<row.controls[i];
            info<<"\r\n";
        }
        if (row.access=="Fixe à la création") info<<tr("Contrainte SC : cette valeur est fixée à la création du graphe.\r\n");
        if (row.access=="Constante à exposer") info<<tr("Pour l’automatiser, remplacez la constante par un argument déclaré après input.\r\n");
        info<<tr(row.note);
        put(232,info.str());
    }
    void fillTable() {
        HWND list=GetDlgItem(panel,239);
        ListView_DeleteAllItems(list);
        for (int i=0;i<static_cast<int>(rows.size());++i) {
            const auto& row=rows[i];
            const std::string* fields[]={&row.call,&row.name,&row.access};
            for (int col=0;col<3;++col) {
                auto value=wide(col==0 || col==2?tr(*fields[col]):*fields[col]);
                LVITEMW item{};item.mask=LVIF_TEXT;item.iItem=i;item.iSubItem=col;item.pszText=value.data();
                SendMessageW(list,col?LVM_SETITEMTEXTW:LVM_INSERTITEMW,i,reinterpret_cast<LPARAM>(&item));
            }
        }
        if (!rows.empty()) {
            const auto first=std::find_if(rows.begin(),rows.end(),[](const DspArgument& r) {
                return !r.scClass.empty() && (r.access=="Réglable" || r.access=="Constante à exposer");
            });
            const int index=first==rows.end()?0:static_cast<int>(first-rows.begin());
            ListView_SetItemState(list,index,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
            ListView_EnsureVisible(list,index,FALSE);
        }
    }
    void detailArea(int top,int bottom) {
        RECT box{10,top,287,bottom};MapDialogRect(panel,&box);
        MoveWindow(GetDlgItem(panel,232),box.left,box.top,box.right-box.left,box.bottom-box.top,TRUE);
    }
    void readHelpPage(bool keepDeclarations=false) {
        // Entries: 0 analysis, 1 argument declarations, then one documentation page per SC class.
        const auto selected=SendDlgItemMessageW(panel,237,CB_GETCURSEL,0,0);
        const bool declare=selected==1;
        const bool docs=selected>=2 && static_cast<size_t>(selected-2)<helpClasses.size();
        const bool summary=!declare && !docs;
        for (auto id:{239,240,241}) showP(id,summary);
        for (int id=320;id<=333;++id) showP(id,declare);
        showP(232,!declare);
        if (declare) {if (!keepDeclarations) loadDeclarations();return;}
        detailArea(summary?193:75,264);
        if (summary) {readArgument();return;}
        const auto& name=helpClasses[selected-2];
        PWSTR programFiles=nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFiles,0,nullptr,&programFiles))) {
            put(232,tr("Impossible de localiser Program Files."));return;
        }
        auto file=std::filesystem::path(programFiles)/L"SuperCollider-3.14.1"/L"HelpSource"/L"Classes"/(name+".schelp");
        CoTaskMemFree(programFiles);
        std::ifstream in(file);
        if (!in) {put(232,tr("Aucune page locale trouvée pour ")+name+tr(" dans SuperCollider 3.14.1."));return;}
        std::ostringstream doc;
        bool code=false;
        for (std::string line;std::getline(in,line);) {
            if (line=="::") {code=false;continue;}
            if (!code) {
                const auto sep=line.find("::");
                if (sep!=line.npos && sep>0 && std::all_of(line.begin(),line.begin()+sep,
                    [](unsigned char ch){return std::isalpha(ch);})) {
                    auto tag=line.substr(0,sep);
                    std::transform(tag.begin(),tag.end(),tag.begin(),[](unsigned char ch){return static_cast<char>(std::tolower(ch));});
                    if (tag=="code" && sep+2==line.size()) {code=true;continue;}
                    if (tag=="class" || tag=="summary" || tag=="argument" || tag=="method" || tag=="categories" ||
                        tag=="related" || tag=="description" || tag=="examples" || tag=="classmethods" ||
                        tag=="instancemethods" || tag=="section" || tag=="subsection")
                        line.replace(sep,2,"  ");
                }
            }
            if (!code) {
                for (std::string prefix:{"link::","code::","strong::","emphasis::","teletype::"}) {
                    size_t pos=0;
                    while ((pos=line.find(prefix,pos))!=line.npos) {
                        auto end=line.find("::",pos+prefix.size());
                        if (end==line.npos) break;
                        line.erase(end,2);line.erase(pos,prefix.size());pos=end-prefix.size();
                    }
                }
            }
            doc<<line<<"\r\n";
        }
        put(232,doc.str());
    }
    // ---- DSP declarations: the list edits a copy; Regenerate variables writes
    // the signature and the // @range lines into the function, nothing else.
    std::vector<Declaration> declared;
    static std::string withoutCR(std::string code) {code.erase(std::remove(code.begin(),code.end(),'\r'),code.end()); return code;}
    void loadDeclarations() {
        declared=declarations(withoutCR(text(panel,204)));
        fillDeclarations(declared.empty()?-1:0);
        put(333,tr("Modifiez la liste, puis Régénérer les variables réécrit |input, …| et les lignes // @range."));
    }
    void fillDeclarations(int select) {
        HWND list=GetDlgItem(panel,320);
        ListView_DeleteAllItems(list);
        for (int i=0;i<static_cast<int>(declared.size());++i) {
            const auto& d=declared[i];
            std::string unit;
            for (unsigned m=0;m<kMacroCount;++m) if (ctl->macroNames[m]==d.name && units[m]!="?") unit=units[m];
            const std::string fields[]={d.name,number(d.min),number(d.max),unit};
            for (int col=0;col<4;++col) {
                auto value=wide(fields[col]);
                LVITEMW item{};item.mask=LVIF_TEXT;item.iItem=i;item.iSubItem=col;item.pszText=value.data();
                SendMessageW(list,col?LVM_SETITEMTEXTW:LVM_INSERTITEMW,i,reinterpret_cast<LPARAM>(&item));
            }
        }
        if (select>=0 && select<static_cast<int>(declared.size())) {
            ListView_SetItemState(list,select,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
            ListView_EnsureVisible(list,select,FALSE);
        }
        readDeclaration();
    }
    int declarationIndex() const {return ListView_GetNextItem(GetDlgItem(panel,320),-1,LVNI_SELECTED);}
    void readDeclaration() {
        const int i=declarationIndex();
        if (i<0 || static_cast<size_t>(i)>=declared.size()) return;
        put(322,declared[i].name); put(324,number(declared[i].min)); put(326,number(declared[i].max));
    }
    bool row(Declaration& d) {
        auto value=[&](int id,float& out) {
            auto t=text(panel,id);
            std::replace(t.begin(),t.end(),',','.');
            std::istringstream in(t); in.imbue(std::locale::classic());
            return static_cast<bool>(in>>out) && (in>>std::ws).eof();
        };
        d.name=text(panel,322);
        d.name.erase(0,d.name.find_first_not_of(" \t")); d.name.erase(d.name.find_last_not_of(" \t")+1);
        if (!value(324,d.min) || !value(326,d.max)) {put(333,tr("Minimum et maximum : nombres, par exemple 0.004 ou 12000."));return false;}
        return true;
    }
    void declare(int id) {
        int i=declarationIndex();
        const bool selected=i>=0 && static_cast<size_t>(i)<declared.size();
        auto previous=declared;
        if (id==327 || id==328) {
            Declaration d;
            if (!row(d)) return;
            if (id==327) {declared.push_back(d); i=static_cast<int>(declared.size())-1;}
            else if (selected) declared[i]=d;
            else {put(333,tr("Sélectionnez la ligne à modifier."));return;}
        } else if (!selected) {put(333,tr("Sélectionnez une ligne."));return;}
        else if (id==329) {declared.erase(declared.begin()+i); i=std::min(i,static_cast<int>(declared.size())-1);}
        else if (id==330 && i>0) {std::swap(declared[i],declared[i-1]); --i;}
        else if (id==331 && i+1<static_cast<int>(declared.size())) {std::swap(declared[i],declared[i+1]); ++i;}
        const auto error=validate(declared,french);
        if (!error.empty()) {declared=previous; put(333,error); return;}
        fillDeclarations(i);
        put(333,tr("Liste modifiée. Régénérer les variables l’écrit dans le code."));
    }
    void regenerateCode() {
        const auto error=validate(declared,french);
        if (!error.empty()) {put(333,error);return;}
        auto code=regenerate(withoutCR(text(panel,204)),declared);
        for (size_t i=0;(i=code.find('\n',i))!=code.npos;i+=2) code.insert(i,1,'\r');
        filling=true; put(204,code); filling=false;
        capture(); refreshModel(); checkAnnotations(); ctl->command("settings");
        fillDeclarations(declarationIndex());
        put(333,std::to_string(declared.size())+tr(" argument(s) écrits dans le code. Évaluer le code pour l’entendre."));
    }
    void page(int next) {
        tab=next;
        const bool inspector=next==234;
        RECT area{10,inspector?73:54,287,next==230?264:167}; MapDialogRect(panel,&area);
        MoveWindow(GetDlgItem(panel,232),area.left,area.top,area.right-area.left,area.bottom-area.top,TRUE);
        for (auto id:{237,238}) showP(id,inspector);
        for (auto id:{211,242,205,243,244}) showP(id,next==233);
        for (auto id:{239,240,241}) showP(id,false);
        for (int id=320;id<=333;++id) showP(id,false);
        if (inspector) {
            rows.clear();helpClasses.clear();
            sheet=dspSheet(text(panel,204),nullptr,&helpClasses,&rows,french);
            fillTable();
            auto combo=GetDlgItem(panel,237);
            SendMessageW(combo,CB_RESETCONTENT,0,0);
            SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wide(tr("Analyse de la fonction")).c_str()));
            SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wide(tr("Déclarer les arguments et leurs bornes")).c_str()));
            for (const auto& name:helpClasses) {
                auto title=wide("Documentation · "+name);
                SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(title.c_str()));
            }
            SendMessageW(combo,CB_SETCURSEL,0,0); readHelpPage();
        }
        if (next==233) checkAnnotations();
        if (next==230) put(232,
            tr("SYNTAXE DU VST — DÉLAI STÉRÉO\r\n"
            "// @range gauche 0.004 0.010\r\n// @range droite 0.004 0.010\r\n"
            "{ |input, gauche, droite|\r\n    var temps = [gauche, droite];\r\n    DelayL.ar(input, 0.010, temps)\r\n}\r\n\r\n"
            "input reçoit le son de la piste. Après input, chaque nom entre les barres | devient un curseur. Écrivez // @range nom minimum maximum sur sa propre ligne. Utilisez le point décimal. Les crochets [gauche, droite] forment la paire stéréo.\r\n\r\n"
            "Déclarez les variables locales avec var au début de la fonction. Séparez les instructions par un point-virgule. La dernière expression fournit la sortie. Entrée ajoute une ligne. Ctrl+Entrée évalue le code. Cliquez sur Fonction pour reprendre la saisie.\r\n\r\n"
            "PREMIER EFFET\r\nChargez un preset puis cliquez sur Start SC. Modifiez la fonction sur plusieurs lignes, puis cliquez sur Évaluer le code. Dry/Wet dose le signal traité.\r\n\r\n"
            "EXPOSER UNE VARIABLE\r\nLPF.ar(input, 1800) contient une fréquence fixe. Remplacez la formule par :\r\n\r\n"
            "// @range coupure 100 12000\r\n{ |input, coupure| LPF.ar(input, coupure) }\r\n\r\n"
            "Le curseur coupure et son automation vont de 100 à 12000 Hz. Jusqu’à seize arguments après input peuvent être exposés. Au-delà de quatre, les flèches sous les curseurs affichent les suivants.\r\n\r\n"
            "BORNER UN RÉSULTAT\r\nPour un délai : demande.clip(0.004, 0.010) garde le résultat entre 4 et 10 ms. Pour une division : // @range diviseur 1 4 exclut zéro.\r\n\r\n"
            "LIRE LA TOILE\r\nChaque axe représente un réglage, dont Dry/Wet. Centre = minimum, bord = maximum. Déplacez un curseur ou relisez une automation pour comparer leurs mouvements. Avec un ou deux axes, les points restent lisibles sur des anneaux.\r\n\r\n"
            "FICHE DSP\r\nLa liste Aide SC donne accès aux pages locales des classes de la formule. La fiche analyse le texte affiché. Une constante à exposer peut devenir un argument. Un temps maximal de délai ou une fenêtre de PitchShift reste fixé à la création. Les annotations SCMixer décrivent ses modèles de référence.\r\n\r\n"
            "CPU DSP ET UGENS\r\nLe pourcentage indique le temps de rendu de cette instance rapporté à la durée audio, sur environ 250 ms. 100 % consomme tout le temps disponible. Le nombre d’UGens provient du graphe compilé, expansion stéréo comprise. Le tiret indique une mesure indisponible."));
        showP(204,next==233);
        if (next!=234) showP(232,next!=233);
        for(auto id:{230,233,234}) InvalidateRect(GetDlgItem(panel,id),nullptr,FALSE);
    }
    std::string sourceName(unsigned i) const {
        static constexpr const char* fr[]={"Aucune","Enveloppe","Graves","Médiums","Aigus","Attaques","Hauteur","Brillance","LFO sinus","Séquence","Aléatoire",
        "Écart spectral","Gain +","Perte","Plus large","Plus étroit","Crêtes +","Crêtes −","Aigus ajoutés"};
        static constexpr const char* en[]={"Off","Envelope","Bass","Mids","Treble","Transients","Pitch","Brightness","Sine LFO","Sequence","Random",
        "Spectral change","Gain","Loss","Wider","Narrower","More crest","Less crest","Added highs"};
        return french?fr[i]:en[i];
    }
    std::string targetName(unsigned i) const {return i?ctl->macroTitle(i-1):"Dry/Wet";}
    void refreshMeters() {
        for(unsigned i=0;i<targetCount;++i)
            if(!i || !ctl->macroNames[i-1].empty()) InvalidateRect(GetDlgItem(panel,400+i),nullptr,FALSE);
        const auto& r=ctl->preset.modulation.routes[target];
        auto bus=ctl->preset.modulation.bus[target];
        Features signal{};
        if(bus && (r.source>=Sine && r.source<ColorChange))
            putIfChanged(368,french?"Cette source utilise le tempo. Choisissez une mesure audio pour écouter le bus.":
                "This source uses tempo. Select an audio feature to follow the bus.");
        else if(bus) {
            const bool activeBus=monitor.read(bus,signal);
            const auto label=std::string("Analyzer ")+char('A'+bus-1);
            putIfChanged(368,label+(activeBus?(french?"   ·   connecté":"   ·   connected"):
                (french?"   ·   en attente de la piste source":"   ·   waiting for source track")));
        } else putIfChanged(368,french?"Entrée locale. Sélectionnez Analyzer A à H pour suivre une autre piste.":
            "Local input. Select Analyzer A to H to follow another track.");
        const double base=ctl->getParamNormalized(target);
        auto displayValue=[&](double v){
            std::ostringstream s;
            s.precision(4);
            if(target) s<<ctl->normalizedParamToPlain(target,v);
            else s<<std::lround(100*v)<<" %";
            return s.str();
        };
        putIfChanged(351,targetName(target)+"     "+displayValue(base)+"   →   "+displayValue(scLive && r.source?ctl->levels[target]:base));
    }
    void modLabels() {
        const auto& m=ctl->preset.modulation;
        const auto& r=m.routes[target];
        put(354,(french?"Profondeur     ":"Depth     ")+std::string(r.depth>100?"+":"")+std::to_string(int(r.depth)-100)+" %");
        put(355,(french?"Attaque   ":"Attack   ")+std::to_string(r.attack)+" ms");
        put(356,(french?"Relâchement   ":"Release   ")+std::to_string(5*r.release)+" ms");
        put(362,(french?"BPM de secours   ":"Fallback BPM   ")+std::to_string(m.bpm));
        refreshMeters();
    }
    void modulationPage() {
        const bool old=filling; filling=true;
        const auto& m=ctl->preset.modulation;
        if(target && ctl->macroNames[target-1].empty()) target=0;
        for(unsigned i=0;i<targetCount;++i) {
            show(400+i,!i || !ctl->macroNames[i-1].empty());
            put(400+i,targetName(i));
        }
        const auto& r=m.routes[target];
        for(int id:{353,361,370}) SendDlgItemMessageW(panel,id,CB_RESETCONTENT,0,0);
        SendDlgItemMessageW(panel,370,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(french?L"Entrée locale":L"Local input"));
        for(unsigned i=0;i<analyzerCount;++i) {
            auto label=std::wstring(L"Analyzer ")+wchar_t('A'+i);
            SendDlgItemMessageW(panel,370,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        }
        SendDlgItemMessageW(panel,370,CB_SETCURSEL,m.bus[target],0);
        for(unsigned i=0;i<SourceCount;++i)
            SendDlgItemMessageW(panel,353,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wide(sourceName(i)).c_str()));
        for(auto length:{L"4",L"2",L"1",L"1/2",L"1/4"})
            SendDlgItemMessageW(panel,361,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(length));
        SendDlgItemMessageW(panel,353,CB_SETCURSEL,r.source,0);
        SendDlgItemMessageW(panel,361,CB_SETCURSEL,r.rate,0);
        auto set=[&](int id,int lo,int hi,int value){
            SendDlgItemMessageW(panel,id,TBM_SETRANGE,FALSE,MAKELONG(lo,hi));
            SendDlgItemMessageW(panel,id,TBM_SETPOS,TRUE,value);
        };
        set(357,0,200,r.depth);set(358,0,100,r.attack);set(359,0,200,r.release);set(363,40,240,m.bpm);
        put(350,french?"Cibles   /   modulation":"Targets   /   modulation");
        put(360,french?"Cycle en temps":"Cycle in beats");
        put(364,french?"Séquence partagée    /    16 pas":"Shared sequence    /    16 steps");
        put(365,french?"Choisissez Séquence comme source. Cliquez sur un pas pour régler son niveau de 0 à 100 %.":
            "Select Sequence as the source. Click a step to cycle its level from 0 to 100%.");
        put(366,french?"Retirer la source":"Remove source");
        put(367,french?"Inverser la profondeur":"Invert depth");
        put(369,french?"Trait orange   ·   base       Barre verte   ·   sortie":"Orange tick   ·   base       Green bar   ·   output");
        modLabels();
        for(int i=430;i<=445;++i) InvalidateRect(GetDlgItem(panel,i),nullptr,FALSE);
        filling=old;
    }
    void modChange(int id) {
        if(id>=400 && id<=416) {target=id-400;modulationPage();return;}
        auto& m=ctl->preset.modulation;
        auto& r=m.routes[target];
        const auto pos=[&](){return static_cast<uint8_t>(SendDlgItemMessageW(panel,id,TBM_GETPOS,0,0));};
        if(id==353 || id==361 || id==370) {
            auto index=SendDlgItemMessageW(panel,id,CB_GETCURSEL,0,0);
            if(index==CB_ERR) return;
            if(id==370) {
                m.bus[target]=static_cast<uint8_t>(index);
                if(index && (r.source==Off || (r.source>=Sine && r.source<ColorChange))) r.source=Envelope;
                if(!index && r.source>=ColorChange) r.source=Envelope;
            } else if(id==353) {
                r.source=static_cast<uint8_t>(index);
                if(r.source>=ColorChange && !m.bus[target]) m.bus[target]=2;
            } else r.rate=static_cast<uint8_t>(index);
        } else if(id==357) r.depth=pos();
        else if(id==358) r.attack=pos();
        else if(id==359) r.release=pos();
        else if(id==363) m.bpm=pos();
        else if(id==366) r.source=Off;
        else if(id==367) r.depth=200-r.depth;
        else if(id>=430 && id<=445) {
            auto& step=m.steps[id-430];
            step=(step+1)%5;
            InvalidateRect(GetDlgItem(panel,id),nullptr,FALSE);
        } else return;
        capture();ctl->command("settings");
        if(id==353 || id==366 || id==367 || id==370) modulationPage(); else modLabels();
    }

    void draw(const DRAWITEMSTRUCT& d) {
        if(d.CtlID==275) {graphics::button(d,top==4);return;}
        if(d.CtlID>=400 && d.CtlID<=416) {
            unsigned i=d.CtlID-400;
            auto route=ctl->preset.modulation.routes[i];
            const double base=ctl->getParamNormalized(i);
            auto bus=ctl->preset.modulation.bus[i];
            auto prefix=bus && route.source && (route.source<Sine || route.source>=ColorChange)?std::string(1,char('A'+bus-1))+" · ":"";
            graphics::modRow(d,wide(targetName(i)),wide(prefix+sourceName(route.source)),target==i,route.source!=0,
                base,scLive && route.source?ctl->levels[i]:base);
            return;
        }
        if(d.CtlID>=430 && d.CtlID<=445) {
            graphics::step(d,ctl->preset.modulation.steps[d.CtlID-430]);return;
        }
        if (d.CtlID>=270 && d.CtlID<=273) {
            graphics::button(d,static_cast<int>(d.CtlID)-270==top);
            if (d.CtlID==272) {
                // SC state in the tab title: green when a compiled graph processes this instance.
                const auto dc=d.hDC; const int saved=SaveDC(dc);
                const int cy=(d.rcItem.top+d.rcItem.bottom)/2, x=d.rcItem.left+9, r=4;
                SelectObject(dc,GetStockObject(DC_PEN)); SelectObject(dc,GetStockObject(DC_BRUSH));
                const COLORREF led=scLive?RGB(76,201,110):RGB(240,154,38);
                SetDCPenColor(dc,led); SetDCBrushColor(dc,led);
                Ellipse(dc,x-r,cy-r,x+r,cy+r);
                RestoreDC(dc,saved);
            }
            return;
        }
        if (d.CtlID!=231) {
            graphics::button(d,d.CtlID==static_cast<unsigned>(tab) || d.CtlID==343 || d.CtlID==209 || d.CtlID==332 || (d.CtlID==302 && testing));
            return;
        }
        std::vector<std::wstring> labels;
        std::vector<double> values;
        for (unsigned i=0;i<kMacroCount;++i) if (!ctl->macroNames[i].empty()) {
            labels.push_back(wide(ctl->macroNames[i]));values.push_back(ctl->getParamNormalized(i+1));
        }
        labels.push_back(L"Dry/Wet");values.push_back(ctl->getParamNormalized(kWet));
        graphics::radar(d,labels,values);
    }
    void showMacros() {
        const auto pages=macroPages();
        if (macroPage>=pages) macroPage=pages-1;
        for (unsigned s=0;s<kMacroSlots;++s) {
            const auto i=slotMacro(s);
            const std::string name=i<kMacroCount?ctl->macroNames[i]:std::string{};
            put(220+s,name);
            const auto mode=name.empty()?SW_HIDE:SW_SHOWNA;
            if (mode!=SW_HIDE) {
                std::ostringstream limits;
                limits.precision(4);
                limits<<ctl->normalizedParamToPlain(i+1,ctl->getParamNormalized(i+1))<<"   ["
                      <<ctl->normalizedParamToPlain(i+1,0.)<<" .. "<<ctl->normalizedParamToPlain(i+1,1.)<<"]";
                if (!units[i].empty() && units[i]!="?") limits<<" "<<units[i];
                put(224+s,limits.str());
            }
            for (int id:{224,220,216}) showP(id+static_cast<int>(s),mode!=SW_HIDE);
        }
        const auto pager=pages>1?SW_SHOWNA:SW_HIDE;
        if (pages>1) {
            const auto first=macroPage*kMacroSlots+1, last=std::min(first+kMacroSlots-1,namedMacros());
            put(254,tr("Curseurs ")+std::to_string(first)+"–"+std::to_string(last)+tr(" sur ")+std::to_string(namedMacros()));
        }
        for (auto id:{252,253,254}) showP(id,pager!=SW_HIDE);
        InvalidateRect(GetDlgItem(panel,231),nullptr,FALSE);
    }
#endif
    void display() {
        filling=true;
        auto code=ctl->preset.code;
        for (size_t i=0;(i=code.find('\n',i))!=code.npos;++i)
            if (!i || code[i-1]!='\r') {code.insert(i,1,'\r'); ++i;}
        auto quick=GetDlgItem(panel,340);
        auto index=SendMessageW(quick,CB_FINDSTRINGEXACT,-1,reinterpret_cast<LPARAM>(wide(ctl->preset.name).c_str()));
        SendMessageW(quick,CB_SETCURSEL,index,0);
        EnableWindow(GetDlgItem(panel,343),index!=CB_ERR);
        put(201,ctl->preset.name); put(204,code); put(205,ctl->preset.notes);
        CheckDlgButton(panel,207,ctl->preset.automatic?BST_CHECKED:BST_UNCHECKED);
#if SCFX_EMBEDDED_SC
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
#if SCFX_EMBEDDED_SC
        for (unsigned i=0;i<ctl->preset.macros.size();++i)
            ctl->preset.macros[i]=static_cast<float>(ctl->getParamNormalized(i+1));
#endif
        ctl->preset.wet=static_cast<float>(ctl->getParamNormalized(kWet));
    }
#if SCFX_ROUTING
    std::string shownPorts;
    std::vector<std::string> keys[2];
    void refreshPorts() {
        if (!keys[0].empty() && shownPorts==ctl->portList) return;
        shownPorts=ctl->portList;
        for (int i=0;i<2;++i) {
            keys[i]={"-"};
            SendDlgItemMessageW(panel,213+i,CB_RESETCONTENT,0,0);
            SendDlgItemMessageW(panel,213+i,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(i?wide(tr("Piste (le résultat sort sur la piste)")).c_str():wide(tr("Piste (la fonction traite le son de la piste)")).c_str()));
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
                SendDlgItemMessageW(panel,213+i,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wide(tr("Port indisponible")).c_str()));
                pos=keys[i].end()-1;
            }
            SendDlgItemMessageW(panel,213+i,CB_SETCURSEL,pos-keys[i].begin(),0);
        }
    }
#endif
#if SCFX_ROUTING
    // TimoxVasio tab: one GET /api/v1/state off the UI thread when the tab opens or Actualiser is
    // clicked. Never on a timer.
    std::thread poller;
    std::atomic<bool> quit{false}, refreshNow{false};
    std::mutex wakeMutex;
    std::condition_variable wake;
    void requestOverview() { {std::lock_guard<std::mutex> lock(wakeMutex); refreshNow=true;} wake.notify_all(); }
    std::mutex overviewMutex;
    VasioOverview overview[2];
    bool overviewFresh=false;
    void startPolling() {
        if (poller.joinable()) return;
        quit=false;
        poller=std::thread([this] {
            while (!quit) {
                if (refreshNow.exchange(false)) {
                    std::string body;
                    const bool reachable=fetchVasioState(body);
                    auto english=vasioOverview(reachable,body,false);
                    auto french=vasioOverview(reachable,body,true);
                    std::lock_guard<std::mutex> lock(overviewMutex);
                    overview[0]=std::move(english); overview[1]=std::move(french); overviewFresh=true;
                }
                std::unique_lock<std::mutex> lock(wakeMutex);
                wake.wait(lock,[this] { return quit.load() || refreshNow.load(); });
            }
        });
    }
    void stopPolling() { {std::lock_guard<std::mutex> lock(wakeMutex); quit=true;} wake.notify_all(); if (poller.joinable()) poller.join(); }
    void showOverview() {
        VasioOverview view;
        {
            std::lock_guard<std::mutex> lock(overviewMutex);
            if (!overviewFresh) return;
            view=overview[french?1:0]; overviewFresh=false;
        }
        putIfChanged(311,view.engine);
        std::string routes;
        for (const auto& r:view.routes) routes+=(routes.empty()?"":"\r\n")+r;
        putIfChanged(312,view.reachable?(routes.empty()?tr("Aucune route."):routes):"—");
        putIfChanged(315,tr("Routes déployées dans TimoxVasio : ")+std::to_string(view.routes.size())+
            (view.instanceRoutes?tr(", dont ")+std::to_string(view.instanceRoutes)+tr(" demandées par SC FX [SC FX]"):""));
    }
#else
    void showOverview() {}
#endif
    void list() {
        scan();
        for (int id:{201,340}) {
            SendDlgItemMessageW(panel,id,CB_RESETCONTENT,0,0);
            for (const auto& item:stored)
                SendDlgItemMessageW(panel,id,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wide(item.name).c_str()));
        }
        SendDlgItemMessageW(panel,340,CB_SETDROPPEDWIDTH,420,0);
        display();
    }
    void action(int id) {
#if SCFX_ROUTING
        if (id==260) {ctl->sendMessageID("measure"); return;}
        if (id==215) {
            for (int i=0;i<2;++i) {
                auto selected=SendDlgItemMessageW(panel,213+i,CB_GETCURSEL,0,0);
                if (selected<0 || static_cast<size_t>(selected)>=keys[i].size()) return;
                ctl->routeKeys[i]=keys[i][selected];
            }
            ctl->applyRoutes(); return;
        }
#endif
        if (id==210) {
            ctl->command("stop");
            if (testing) {testing=false; put(302,tr("Signal de test 440 Hz")); InvalidateRect(GetDlgItem(panel,302),nullptr,FALSE);}
            return;
        }
        if ((id==208 || id==209) && testing) {testing=false; put(302,tr("Signal de test 440 Hz"));}
        capture();
        if (id==203) {
            if (scDspByName(ctl->preset.name)) {
                auto message=tr("SC-DSP : dupliquez ce preset pour le modifier.");
                put(211,message); put(293,message); return;
            }
            if (presetPath(ctl->preset.name).empty()) {put(211,tr("Nom de preset invalide.")); put(293,tr("Nom de preset invalide."));return;}
            write(ctl->preset);
            list();
            if (top==1 && !managing) presetInfo();
        } else if (id==202 || id==343) {
            scan();
            const auto* selected=find(id==343 ? text(panel,340) : ctl->preset.name);
            if (!selected || !selected->read(ctl->preset)) {put(211,tr("Preset introuvable."));return;}
            ctl->beginEdit(kWet); ctl->setParamNormalized(kWet,ctl->preset.wet);
            ctl->performEdit(kWet,ctl->preset.wet); ctl->endEdit(kWet);
#if SCFX_EMBEDDED_SC
            for (unsigned i=0;i<ctl->preset.macros.size();++i) {
                ctl->beginEdit(i+1); ctl->setParamNormalized(i+1,ctl->preset.macros[i]);
                ctl->performEdit(i+1,ctl->preset.macros[i]); ctl->endEdit(i+1);
            }
#endif
            macroPage=0;
            display();
            if (id==343) {
                if (testing) {testing=false; put(302,tr("Signal de test 440 Hz"));}
                ctl->command("start");
                return;
            }
            if (top==1 && !managing) presetInfo();
        }
#if SCFX_EMBEDDED_SC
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
#if SCFX_EMBEDDED_SC
            self->style();
#endif
#if SCFX_EMBEDDED_SC
            self->list();
#endif
            SendDlgItemMessageW(hwnd,274,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"English"));
            SendDlgItemMessageW(hwnd,274,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Français"));
            self->languageCaptions();
            self->switchTop(0);
#if SCFX_ROUTING
            self->startPolling();
#endif
#if SCFX_ROUTING
            self->refreshPorts();
#endif
            SetTimer(hwnd,1,700,nullptr); return TRUE;
        }
        if (!self) return FALSE;
#if SCFX_EMBEDDED_SC
        if (m==WM_CTLCOLORDLG) return reinterpret_cast<INT_PTR>(self->bg);
        if (m==WM_CTLCOLORSTATIC || m==WM_CTLCOLOREDIT || m==WM_CTLCOLORLISTBOX || m==WM_CTLCOLORBTN) {
            const auto dc=reinterpret_cast<HDC>(w);
            const int id=GetDlgCtrlID(reinterpret_cast<HWND>(l));
            const bool field=m==WM_CTLCOLOREDIT || m==WM_CTLCOLORLISTBOX || id==232 || id==211 || id==262 || id==293 ||
                id==294 || id==301 || id==311 || id==312;
            SetBkColor(dc,field?graphics::surface:graphics::background);
            const auto macro=id>=220 && id<224?self->slotMacro(id-220):kMacroCount;
            const bool linked=self->tab==234 && macro<kMacroCount &&
                std::find(self->selectedControls.begin(),self->selectedControls.end(),self->ctl->macroNames[macro])!=self->selectedControls.end();
            SetTextColor(dc,linked || id==235 || id==236 || id==250 || id==300 || id==310 || id==350 || id==351 || id==364 || id==263?graphics::accent:graphics::ink);
            return reinterpret_cast<INT_PTR>(field?self->edit:self->bg);
        }
        if (m==WM_DRAWITEM) {self->draw(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;}
        if (m==WM_NOTIFY) {
            auto* nm=reinterpret_cast<NMHDR*>(l);
            if (nm->idFrom==239 && nm->code==LVN_ITEMCHANGED && self->tab==234) {
                self->readArgument();return TRUE;
            }
            if (nm->idFrom==320 && nm->code==LVN_ITEMCHANGED) {self->readDeclaration();return TRUE;}
            if (nm->code==NM_CUSTOMDRAW && (nm->idFrom==206 || (nm->idFrom>=357 && nm->idFrom<=359) || nm->idFrom==363 || (nm->idFrom>=216 && nm->idFrom<=219))) {
                SetWindowLongPtrW(hwnd,DWLP_MSGRESULT,graphics::slider(*reinterpret_cast<NMCUSTOMDRAW*>(l)));return TRUE;
            }
        }
#endif
        if (self->filling) return FALSE;
        try {
            if (m==WM_COMMAND) {
                int id=LOWORD(w);
                if(id==275 && HIWORD(w)==BN_CLICKED) { self->switchTop(4);return TRUE; }
                if(self->top==4 && id>=350 && id<=445) {
                    if((id==353 || id==361 || id==370)?HIWORD(w)==CBN_SELCHANGE:HIWORD(w)==BN_CLICKED)
                        self->modChange(id);
                    return TRUE;
                }
                if (id==340 && HIWORD(w)==CBN_SELCHANGE) {
                    EnableWindow(GetDlgItem(hwnd,343),TRUE);
                    return TRUE;
                }
                if ((id==341 || id==342) && HIWORD(w)==BN_CLICKED) {
                    auto combo=GetDlgItem(hwnd,340);
                    const auto count=SendMessageW(combo,CB_GETCOUNT,0,0);
                    if (count>0) {
                        auto index=SendMessageW(combo,CB_GETCURSEL,0,0);
                        if (index==CB_ERR) index=id==341 ? 0 : -1;
                        SendMessageW(combo,CB_SETCURSEL,(index+count+(id==341?-1:1))%count,0);
                        EnableWindow(GetDlgItem(hwnd,343),TRUE);
                    }
                    return TRUE;
                }
                if (id==343 && HIWORD(w)==BN_CLICKED) {self->action(id);return TRUE;}
                if (id==274 && HIWORD(w)==CBN_SELCHANGE) {self->changeLanguage();return TRUE;}
#if SCFX_EMBEDDED_SC
                if (id==240 && HIWORD(w)==BN_CLICKED) {
                    const int index=ListView_GetNextItem(GetDlgItem(hwnd,239),-1,LVNI_SELECTED);
                    if (index>=0 && static_cast<size_t>(index)<self->rows.size()) {
                        const auto found=std::find(self->helpClasses.begin(),self->helpClasses.end(),self->rows[index].scClass);
                        if (found!=self->helpClasses.end()) {
                            SendDlgItemMessageW(hwnd,237,CB_SETCURSEL,2+(found-self->helpClasses.begin()),0);
                            self->readHelpPage();
                        }
                    }
                    return TRUE;
                }
                if (id==237 && HIWORD(w)==CBN_SELCHANGE) {self->readHelpPage();return TRUE;}
                if ((id==252 || id==253) && HIWORD(w)==BN_CLICKED) {
                    self->turnPage(id==252?-1:1);return TRUE;
                }
                if ((id==230 || id==233 || id==234) && HIWORD(w)==BN_CLICKED) {
                    self->page(id);return TRUE;
                }
                if (id>=327 && id<=331 && HIWORD(w)==BN_CLICKED) {self->declare(id);return TRUE;}
                if (id==332 && HIWORD(w)==BN_CLICKED) {self->regenerateCode();return TRUE;}
#endif
                if (id>=270 && id<=273 && HIWORD(w)==BN_CLICKED) {self->switchTop(id-270);return TRUE;}
                if (id==281 && HIWORD(w)==BN_CLICKED) {self->managing=!self->managing; self->switchTop(1);return TRUE;}
                if (id>=287 && id<=291 && HIWORD(w)==BN_CLICKED) {self->manage(id);return TRUE;}
                if (id==283 && HIWORD(w)==EN_CHANGE) {self->fillManager(text(hwnd,286));return TRUE;}
                if (id==284 && HIWORD(w)==LBN_SELCHANGE) {self->readManaged();return TRUE;}
                if (id==284 && HIWORD(w)==LBN_DBLCLK) {
                    if (const auto* s=self->managed()) {self->put(201,s->name); self->action(202);}
                    return TRUE;
                }
                if (id==304 && HIWORD(w)==BN_CLICKED) {
                    // Shared log of the plug-in instances and their relays.
                    const auto path=logPath();
                    std::error_code ec;
                    if (!path.empty() && std::filesystem::exists(path,ec))
                        ShellExecuteW(nullptr,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
                    else if (!path.empty()) {
                        std::filesystem::create_directories(path.parent_path(),ec);
                        ShellExecuteW(nullptr,L"open",path.parent_path().c_str(),nullptr,nullptr,SW_SHOWNORMAL);
                    }
                    return TRUE;
                }
                if (id==302 && HIWORD(w)==BN_CLICKED) {
                    self->testing=!self->testing;
                    self->put(302,self->testing?self->tr("Arrêter le test"):self->tr("Signal de test 440 Hz"));
                    self->ctl->sendMessageID(self->testing?"test-on":"test-off");
                    return TRUE;
                }
#if SCFX_ROUTING
                if (id==313 && HIWORD(w)==BN_CLICKED) {self->put(317,openVasioApplication(self->french));return TRUE;}
                if (id==314 && HIWORD(w)==BN_CLICKED) {self->requestOverview(); self->ctl->sendMessageID("route-refresh");return TRUE;}
                if ((id==213 || id==214) && HIWORD(w)==CBN_DROPDOWN) {self->ctl->sendMessageID("route-refresh");return TRUE;}
                if (id==260 && HIWORD(w)==BN_CLICKED) {self->action(id);return TRUE;}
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
                    self->capture();
#if SCFX_EMBEDDED_SC
                    if (id==204) self->checkAnnotations();
#endif
                    self->ctl->command("settings");
                }
            } else if (m==WM_HSCROLL) {
                const auto slider=reinterpret_cast<HWND>(l);
                ParamID parameter=kWet;
#if SCFX_EMBEDDED_SC
                const int id=GetDlgCtrlID(slider);
                if ((id>=357 && id<=359) || id==363) {self->modChange(id);return TRUE;}
                if (id>=216 && id<=219) {
                    const auto macro=self->slotMacro(id-216);
                    if (macro>=kMacroCount) return FALSE;
                    parameter=macro+1;
                }
#endif
                auto value=SendMessageW(slider,TBM_GETPOS,0,0)/100.;
                self->ctl->beginEdit(parameter);self->ctl->setParamNormalized(parameter,value);
                self->ctl->performEdit(parameter,value);self->ctl->endEdit(parameter);
#if SCFX_EMBEDDED_SC
                self->showMacros();
#endif
            } else if (m==WM_TIMER) {
                if(w==2) {
                    if(self->top==4) {
                        self->ctl->sendMessageID("mod-levels");
                        self->refreshMeters();
                    }
                    return TRUE;
                }
#if SCFX_ROUTING
                // Also while a list is open: opening it asks the relay for a fresh list (route-refresh),
                // whose answer replaces the open entries. refreshPorts() touches the lists only when the
                // ports changed, so browsing is not disturbed otherwise.
                self->ctl->sendMessageID("route-list"); self->refreshPorts();
#endif
                self->ctl->command("status");
#if SCFX_EMBEDDED_SC
                const auto& status=self->ctl->status;
                if (status!=self->displayedStatus) {
                    const auto first=status.find('\n');
                    const auto second=first==status.npos?status.npos:status.find('\n',first+1);
                    if (second!=status.npos) {
                        self->scMeter=status.substr(0,first);
                        self->scState=status.substr(first+1,second-first-1);
                        self->scMessage=status.substr(second+1);
                        self->put(235,self->scMeter);
                        self->put(236,self->tr(self->scState));
                        if (text(hwnd,211)!=self->scMessage) self->put(211,uiDiagnostic(self->scMessage,self->french));
                        const bool live=self->scState.rfind("SC actif",0)==0;
                        if (live!=self->scLive) {self->scLive=live; InvalidateRect(GetDlgItem(hwnd,272),nullptr,FALSE);}
                        if (self->top==2) self->scReport();
                    }
                    self->displayedStatus=status;
                }
                self->showMacros();
                self->syncSliders();
#endif
#if SCFX_ROUTING
                {
                    auto status=self->ctl->bridgeStatus;
                    for (size_t i=0;(i=status.find('\n',i))!=status.npos;++i) if (!i || status[i-1]!='\r') {status.insert(i,1,'\r'); ++i;}
                    self->putIfChanged(262,uiDiagnostic(status,self->french));
                    const auto line=self->ctl->bridgeStatus.substr(0,self->ctl->bridgeStatus.find('\n'));
                    self->putIfChanged(265,uiDiagnostic(line,self->french));
                }
                self->showOverview();
#endif
                SendDlgItemMessageW(hwnd,206,TBM_SETPOS,TRUE,static_cast<int>(100*self->ctl->getParamNormalized(kWet)+0.5));
            }
        } catch (const std::exception&) {self->put(211,self->tr("Erreur de lecture ou d’écriture du preset."));}
        return FALSE;
    }
public:
#if SCFX_EMBEDDED_SC
    ~Editor() override {
#if SCFX_ROUTING
        stopPolling();
#endif
        DeleteObject(bg); DeleteObject(edit); DeleteObject(heading); DeleteObject(mono);}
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
        INITCOMMONCONTROLSEX init{sizeof(init),ICC_BAR_CLASSES|ICC_LISTVIEW_CLASSES};InitCommonControlsEx(&init);
        if (!CreateDialogParamW(module,MAKEINTRESOURCEW(101),static_cast<HWND>(parent),procedure,reinterpret_cast<LPARAM>(this))) return kResultFalse;
        RECT r{};GetWindowRect(panel,&r);rect={0,0,r.right-r.left,r.bottom-r.top};
        if (plugFrame) plugFrame->resizeView(this,&rect);
        return CPluginView::attached(parent,type);
    }
    tresult PLUGIN_API removed() override {
#if SCFX_ROUTING
        stopPolling();
#endif
        if (panel) {capture();ctl->command("settings");DestroyWindow(panel);panel=nullptr;}
        return CPluginView::removed();
    }
};
}
#endif
#if SCFX_EMBEDDED_SC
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
#if SCFX_EMBEDDED_SC
    if (result==kResultOk) {
        // IDs 1-4 keep their meaning, so automation in older projects still targets the same arguments.
        for (unsigned i=0;i<kMacroCount;++i) {
            String128 title{};
            UString(title,128).fromAscii(("Macro "+std::to_string(i+1)).c_str());
            parameters.addParameter(new RangeParameter(title,i+1,nullptr,0.,1.,0.,0,ParameterInfo::kIsHidden|ParameterInfo::kIsReadOnly));
        }
    }
#endif
    return result;
}
tresult PLUGIN_API Controller::setComponentState(IBStream* stream) {
    if (!readState(stream,preset)) return kResultFalse;
#if SCFX_ROUTING
    bool routing;
    std::string value;
    readRouting(stream,routing,value);
    const auto split=value.find('\n');
    routeKeys[0]=value.substr(0,split); routeKeys[1]=value.substr(split+1);
#endif
#if SCFX_EMBEDDED_SC
    updateMacroNames();
    for (unsigned i=0;i<preset.macros.size();++i) setParamNormalized(i+1,preset.macros[i]);
#endif
    return setParamNormalized(kWet,preset.wet);
}
IPlugView* PLUGIN_API Controller::createView(FIDString view) {
    return view && !std::strcmp(view,ViewType::kEditor)?new Editor(this):nullptr;
}
#if SCFX_EMBEDDED_SC
tresult PLUGIN_API Controller::notify(IMessage* msg) {
    if (msg && msg->getMessageID() && !std::strcmp(msg->getMessageID(),"mod-levels")) {
        const void* data=nullptr; uint32 size=0;
        if (msg->getAttributes()->getBinary("values",data,size)!=kResultOk || !data || size!=sizeof levels) return kResultFalse;
        std::memcpy(levels.data(),data,sizeof levels);
        for(auto& value:levels) if(!(value>=0 && value<=1)) value=0;
        return kResultOk;
    }
    if (msg && msg->getMessageID() && !std::strcmp(msg->getMessageID(),"direct-status")) {
        const void* data=nullptr; uint32 size=0;
        if (msg->getAttributes()->getBinary("text",data,size)!=kResultOk || !data || size>16384) return kResultFalse;
        status.assign(static_cast<const char*>(data),size);return kResultOk;
    }
#if SCFX_ROUTING
    if (msg && msg->getMessageID() && !std::strcmp(msg->getMessageID(),"route-ports")) {
        const void* data=nullptr; uint32 size=0;
        if (msg->getAttributes()->getBinary("ports",data,size)!=kResultOk || !data || !size) return kResultFalse;
        portList.assign(static_cast<const char*>(data),size-1);
        return kResultOk;
    }
#endif
    return EditController::notify(msg);
}
#endif
#if SCFX_ROUTING
// "<host> · <track>", e.g. "Renoise · Basse"; the host name alone when the track has none.
tresult PLUGIN_API Controller::setChannelContextInfos(IAttributeList* list) {
    if (!list) return kInvalidArgument;
    auto narrow=[](const TChar* text) {
        std::u16string w(reinterpret_cast<const char16_t*>(text));
        std::wstring wide(w.begin(),w.end());
        auto size=WideCharToMultiByte(CP_UTF8,0,wide.data(),static_cast<int>(wide.size()),nullptr,0,nullptr,nullptr);
        std::string out(size,'\0');
        if (size) WideCharToMultiByte(CP_UTF8,0,wide.data(),static_cast<int>(wide.size()),out.data(),size,nullptr,nullptr);
        return out;
    };
    String128 track{};
    const bool named=list->getString(ChannelContext::kChannelNameKey,track,sizeof(track))==kResultOk && track[0];
    std::string host;
    FUnknownPtr<IHostApplication> app(hostContext);
    String128 hostName{};
    if (app && app->getName(hostName)==kResultOk) host=narrow(hostName);
    const auto name=named?narrow(track):std::string{};
    label=host.empty()?name:name.empty()?host:host+" · "+name;
    sendLabel();
    return kResultOk;
}
tresult PLUGIN_API Controller::connect(IConnectionPoint* other) {
    const auto result=EditController::connect(other);
    if (result==kResultOk) sendLabel();
    return result;
}
void Controller::sendLabel() {
    if (label.empty()) return;
    auto msg=owned(allocateMessage());
    if (!msg) return;
    msg->setMessageID("label");
    msg->getAttributes()->setBinary("text",label.data(),static_cast<uint32>(label.size()));
    sendMessage(msg);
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
