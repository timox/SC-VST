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
            macroRanges(code,argumentLabels(code));
            put(244,"Ctrl+Entrée : évaluer la fonction   ·   Voir Syntaxe du VST");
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
        const wchar_t* titles[]={L"Appel / origine",L"Argument",L"Accès"};
        const int widths[]={88,86,92};
        for(int i=0;i<3;++i) {
            RECT w{0,0,widths[i],0};MapDialogRect(panel,&w);
            LVCOLUMNW col{};col.mask=LVCF_WIDTH|LVCF_TEXT;col.cx=w.right;col.pszText=const_cast<wchar_t*>(titles[i]);
            SendMessageW(list,LVM_INSERTCOLUMNW,i,reinterpret_cast<LPARAM>(&col));
        }
        LOGFONTW font{};
        GetObjectW(reinterpret_cast<HFONT>(SendMessageW(panel,WM_GETFONT,0,0)),sizeof(font),&font);
        font.lfWeight=FW_BOLD; font.lfHeight=font.lfHeight*5/4;
        heading=CreateFontIndirectW(&font);
        for (auto id:{250,251,235}) SendDlgItemMessageW(panel,id,WM_SETFONT,reinterpret_cast<WPARAM>(heading),TRUE);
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
        if (!valid) {put(232,rows.empty()?sheet:"Sélectionnez un argument dans le tableau.");return;}
        const auto& row=rows[index];
        std::ostringstream info;
        info<<row.call<<"  /  "<<row.name<<"   ·   "<<row.access<<"\r\nExpression : "<<row.expression<<"\r\n";
        if (!row.controls.empty()) {
            info<<"Commandes liées : ";
            for (size_t i=0;i<row.controls.size();++i) info<<(i?", ":"")<<row.controls[i];
            info<<"\r\n";
        }
        if (row.access=="Fixe à la création") info<<"Contrainte SC : cette valeur est fixée à la création du graphe.\r\n";
        if (row.access=="Constante à exposer") info<<"Pour l’automatiser, remplacez la constante par un argument déclaré après input.\r\n";
        info<<row.note;
        put(232,info.str());
    }
    void fillTable() {
        HWND list=GetDlgItem(panel,239);
        ListView_DeleteAllItems(list);
        for (int i=0;i<static_cast<int>(rows.size());++i) {
            const auto& row=rows[i];
            const std::string* fields[]={&row.call,&row.name,&row.access};
            for (int col=0;col<3;++col) {
                auto value=wide(*fields[col]);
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
    void readHelpPage() {
        const auto selected=SendDlgItemMessageW(panel,237,CB_GETCURSEL,0,0);
        const bool summary=selected<=0 || static_cast<size_t>(selected)>helpClasses.size();
        for (auto id:{239,240,241}) ShowWindow(GetDlgItem(panel,id),summary?SW_SHOWNA:SW_HIDE);
        detailArea(summary?193:75,264);
        if (summary) {readArgument();return;}
        const auto& name=helpClasses[selected-1];
        PWSTR programFiles=nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFiles,0,nullptr,&programFiles))) {
            put(232,"Impossible de localiser Program Files.");return;
        }
        auto file=std::filesystem::path(programFiles)/L"SuperCollider-3.14.1"/L"HelpSource"/L"Classes"/(name+".schelp");
        CoTaskMemFree(programFiles);
        std::ifstream in(file);
        if (!in) {put(232,"Aucune page locale trouvée pour "+name+" dans SuperCollider 3.14.1.");return;}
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
    void page(int next) {
        tab=next;
        const bool inspector=next==234;
        RECT area{10,inspector?73:54,287,next==230?264:167}; MapDialogRect(panel,&area);
        MoveWindow(GetDlgItem(panel,232),area.left,area.top,area.right-area.left,area.bottom-area.top,TRUE);
        for (auto id:{237,238}) ShowWindow(GetDlgItem(panel,id),inspector?SW_SHOWNA:SW_HIDE);
        for (auto id:{211,242,205,243,244}) ShowWindow(GetDlgItem(panel,id),next==233?SW_SHOWNA:SW_HIDE);
        for (auto id:{239,240,241}) ShowWindow(GetDlgItem(panel,id),SW_HIDE);
        if (inspector) {
            rows.clear();helpClasses.clear();
            sheet=dspSheet(text(panel,204),nullptr,&helpClasses,&rows);
            fillTable();
            auto combo=GetDlgItem(panel,237);
            SendMessageW(combo,CB_RESETCONTENT,0,0);
            SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Analyse de la fonction"));
            for (const auto& name:helpClasses) {
                auto title=wide("Documentation · "+name);
                SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(title.c_str()));
            }
            SendMessageW(combo,CB_SETCURSEL,0,0); readHelpPage();
        }
        if (next==233) checkAnnotations();
        if (next==230) put(232,
            "SYNTAXE DU VST — DÉLAI STÉRÉO\r\n"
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
            ShowWindow(GetDlgItem(panel,224+s),mode);
            ShowWindow(GetDlgItem(panel,220+s),mode);
            ShowWindow(GetDlgItem(panel,216+s),mode);
        }
        const auto pager=pages>1?SW_SHOWNA:SW_HIDE;
        if (pages>1) {
            const auto first=macroPage*kMacroSlots+1, last=std::min(first+kMacroSlots-1,namedMacros());
            put(254,"Curseurs "+std::to_string(first)+"–"+std::to_string(last)+" sur "+std::to_string(namedMacros()));
        }
        for (auto id:{252,253,254}) ShowWindow(GetDlgItem(panel,id),pager);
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
            SendDlgItemMessageW(panel,213+i,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(i?L"Aucun envoi":L"Aucun retour (son de la piste)"));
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
#ifdef SCFX_DIRECT
            self->list();
#else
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
            const auto macro=id>=220 && id<224?self->slotMacro(id-220):kMacroCount;
            const bool linked=self->tab==234 && macro<kMacroCount &&
                std::find(self->selectedControls.begin(),self->selectedControls.end(),self->ctl->macroNames[macro])!=self->selectedControls.end();
            SetTextColor(dc,linked || id==235 || id==236 || id==250?graphics::accent:graphics::ink);
            return reinterpret_cast<INT_PTR>(field?self->edit:self->bg);
        }
        if (m==WM_DRAWITEM) {self->draw(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;}
        if (m==WM_NOTIFY) {
            auto* nm=reinterpret_cast<NMHDR*>(l);
            if (nm->idFrom==239 && nm->code==LVN_ITEMCHANGED && self->tab==234) {
                self->readArgument();return TRUE;
            }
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
                if (id==240 && HIWORD(w)==BN_CLICKED) {
                    const int index=ListView_GetNextItem(GetDlgItem(hwnd,239),-1,LVNI_SELECTED);
                    if (index>=0 && static_cast<size_t>(index)<self->rows.size()) {
                        const auto found=std::find(self->helpClasses.begin(),self->helpClasses.end(),self->rows[index].scClass);
                        if (found!=self->helpClasses.end()) {
                            SendDlgItemMessageW(hwnd,237,CB_SETCURSEL,1+(found-self->helpClasses.begin()),0);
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
#endif
#ifndef SCFX_DIRECT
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
#ifdef SCFX_DIRECT
                    if (id==204) self->checkAnnotations();
#endif
                    self->ctl->command("settings");
                }
            } else if (m==WM_HSCROLL) {
                const auto slider=reinterpret_cast<HWND>(l);
                ParamID parameter=kWet;
#ifdef SCFX_DIRECT
                const int id=GetDlgCtrlID(slider);
                if (id>=216 && id<=219) {
                    const auto macro=self->slotMacro(id-216);
                    if (macro>=kMacroCount) return FALSE;
                    parameter=macro+1;
                }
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
                self->syncSliders();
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
        INITCOMMONCONTROLSEX init{sizeof(init),ICC_BAR_CLASSES|ICC_LISTVIEW_CLASSES};InitCommonControlsEx(&init);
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
    // A new latency measurement: the host re-reads getLatencySamples and realigns the track.
    if (msg && msg->getMessageID() && !std::strcmp(msg->getMessageID(),"latency-changed")) {
        if (componentHandler) componentHandler->restartComponent(kLatencyChanged);
        return kResultOk;
    }
    if (msg && msg->getMessageID() && !std::strcmp(msg->getMessageID(),"route-ports")) {
        const void* data=nullptr; uint32 size=0;
        if (msg->getAttributes()->getBinary("ports",data,size)!=kResultOk || !data || !size) return kResultFalse;
        portList.assign(static_cast<const char*>(data),size-1);
        return kResultOk;
    }
    return EditController::notify(msg);
}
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
