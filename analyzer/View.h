#pragma once
#ifdef _WIN32
#include <commctrl.h>
#else
#include <cairo/cairo-xlib.h>
#include <X11/Xatom.h>
#endif
namespace timox::analyzer {
class View final : public CPluginView
#ifndef _WIN32
    ,public Linux::ITimerHandler
#endif
{
    static constexpr int width=520,height=626;
    static constexpr int bg=0x10151e,panel=0x1a2534,track=0x344356,ink=0xeaf0f6,
                         muted=0xabbccc,mint=0x65e3c2,amber=0xffbc75;
    IPtr<AnalyzerController> ctl;
    bool dragging=false;
    Features levels{};
#ifdef _WIN32
    HWND window=nullptr;
    HDC dc=nullptr;
    static COLORREF color(int c) {return RGB(c>>16,(c>>8)&255,c&255);}
    void box(int x,int y,int w,int h,int c) {
        RECT r{x,y,x+w,y+h};SetDCBrushColor(dc,color(c));
        FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    void text(int x,int y,const std::string& str,int c=ink) {
        SetTextColor(dc,color(c));TextOutA(dc,x,y-14,str.c_str(),int(str.size()));
    }
#else
    FUnknownPtr<Linux::IRunLoop> loop;
    Display* display=nullptr;
    Window window=0;
    cairo_surface_t* surface=nullptr;
    cairo_t* dc=nullptr;
    void color(int c) {cairo_set_source_rgb(dc,((c>>16)&255)/255.,((c>>8)&255)/255.,(c&255)/255.);}
    void box(int x,int y,int w,int h,int c) {
        color(c);cairo_rectangle(dc,x,y,w,h);cairo_fill(dc);
    }
    void text(int x,int y,const std::string& str,int c=ink) {
        color(c);cairo_move_to(dc,x,y);cairo_show_text(dc,str.c_str());
    }
#endif
    void paint() {
        const int selected=int(std::lround(ctl->getParamNormalized(busId)*7));
        const auto gain=ctl->getParamNormalized(gainId);
        const auto status=ctl->reading.status;
        box(0,0,width,height,bg);
        text(20,30,"SC   /   ANALYZER",mint);
        const bool bypass=ctl->getParamNormalized(bypassId)>=0.5;
        box(396,11,104,28,bypass?amber:track);
        text(418,30,bypass?"BYPASS":"ACTIVE",bypass?bg:ink);
        text(20,61,"BUS",muted);
        text(110,61,bypass?"Bypass":status==1?"Signal de controle actif":status==2?
             "Bus occupe - choisir une autre lettre":status==3?"Memoire indisponible":"En attente du signal",
             status>1?amber:muted);
        for(int i=0;i<8;++i) {
            box(20+61*i,74,53,35,i==selected?mint:track);
            text(42+61*i,97,std::string(1,char('A'+i)),i==selected?bg:ink);
        }
        box(20,126,480,211,panel);
        const char* labels[]={"","Enveloppe","Graves","Mediums","Aigus","Attaques","Hauteur","Brillance"};
        for(unsigned i=1;i<=7;++i) {
            int y=123+27*i;
            text(34,y+4,labels[i]);
            box(146,y-6,280,8,track);
            box(146,y-6,int(280*levels[i]),8,i==5?amber:mint);
            text(442,y+4,std::to_string(int(levels[i]*100+0.5f))+"%",muted);
        }
        text(20,369,"Sensibilite");
        box(146,360,280,5,track);box(146,360,int(280*gain),5,mint);
        box(145+int(280*gain),354,3,17,amber);
        text(440,369,std::to_string(int(std::lround(gain*48-24)))+" dB",mint);
        const int ref=int(std::lround(ctl->getParamNormalized(referenceId)*8));
        text(20,409,"Avant / ref.",muted);
        for(int i=0;i<=8;++i) {
            box(142+i*40,389,37,29,i==ref?amber:track);
            text(142+i*40+(i?13:5),409,i?std::string(1,char('A'+i-1)):"Off",i==ref?bg:ink);
        }
        box(20,432,480,173,panel);
        if(!ref || ref==selected+1 || !ctl->reading.compared || bypass) {
            text(34,468,"COMPARAISON  /  AVANT ET APRES",mint);
            text(34,502,"1   Avant l'effet, placer un Analyzer sur A.");
            text(34,530,"2   Apres l'effet, choisir le bus B et la reference A.");
            text(34,574,!ref?"Comparaison desactivee":ref==selected+1?
                 "La reference doit utiliser un autre bus.":"En attente de la reference",amber);
            return;
        }
        const auto& d=ctl->reading.change;
        char line[128];
        std::snprintf(line,sizeof line,"%c vers %c    /    Ecart spectral %.1f %%", 'A'+ref-1,'A'+selected,100*d.distance);
        text(34,456,line,mint);
        const char* labelsHz[]={"50","90","150","250","400","630","1k","1.6k","2.5k","4k","6.4k","11k"};
        box(31,506,456,1,muted);
        for(int i=0;i<12;++i) {
            int h=int(std::lround(38*std::sqrt(std::abs(d.shift[i]))));
            box(35+38*i,d.shift[i]>0?506-h:507,26,h,d.shift[i]>0?mint:amber);
            text(33+38*i,562,labelsHz[i],muted);
        }
        std::snprintf(line,sizeof line,"RMS %+.1f dB     Crete/RMS %+.1f dB     Largeur %+.0f pts",
                      d.level,d.crest,100*d.width);
        text(34,592,line);
    }
    void poll() {
        ctl->sendMessageID("read");
        for(unsigned i=1;i<=7;++i) {
            float v=ctl->reading.values[i];
            levels[i]=std::max(levels[i]*0.79f,v>=0 && v<=1?v:0.f);
        }
    }
    void set(ParamID id,double value) {
        ctl->setParamNormalized(id,value);ctl->performEdit(id,value);
    }
    void move(int x) {if(dragging) set(gainId,std::clamp((x-146)/280.,0.,1.));}
    void up() {if(dragging) ctl->endEdit(gainId);dragging=false;}
    void down(int x,int y) {
        up();
        if(y>=389 && y<418 && x>=142 && x<502) {
            ctl->beginEdit(referenceId);set(referenceId,((x-142)/40)/8.);ctl->endEdit(referenceId);
        } else if(x>=20 && x<500 && y>=74 && y<109) {
            ctl->beginEdit(busId);set(busId,((x-20)/61)/7.);ctl->endEdit(busId);
        } else if(y>=345 && y<382 && x>=135 && x<=436) {
            dragging=true;ctl->beginEdit(gainId);move(x);
        } else if(y>=11 && y<39 && x>=396 && x<500) {
            ctl->beginEdit(bypassId);set(bypassId,ctl->getParamNormalized(bypassId)<0.5?1:0);ctl->endEdit(bypassId);
        }
    }
public:
    explicit View(AnalyzerController* c):ctl(c) {rect={0,0,width,height};}
#ifdef _WIN32
    static LRESULT CALLBACK proc(HWND hwnd,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR ref) {
        auto& self=*reinterpret_cast<View*>(ref);
        const int x=short(LOWORD(l)),y=short(HIWORD(l));
        switch(m) {
        case WM_LBUTTONDOWN:self.down(x,y);if(self.dragging) SetCapture(hwnd);return 0;
        case WM_MOUSEMOVE:self.move(x);return 0;
        case WM_LBUTTONUP:self.up();if(GetCapture()==hwnd) ReleaseCapture();return 0;
        case WM_CAPTURECHANGED:self.up();return 0;
        case WM_TIMER:self.poll();InvalidateRect(hwnd,nullptr,FALSE);return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps{};auto screen=BeginPaint(hwnd,&ps);
            self.dc=CreateCompatibleDC(screen);
            auto bitmap=CreateCompatibleBitmap(screen,width,height);
            auto old=SelectObject(self.dc,bitmap);
            auto font=CreateFontW(-15,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
            auto saved=SelectObject(self.dc,font);SetBkMode(self.dc,TRANSPARENT);
            self.paint();BitBlt(screen,0,0,width,height,self.dc,0,0,SRCCOPY);
            SelectObject(self.dc,old);SelectObject(self.dc,saved);DeleteObject(font);
            DeleteObject(bitmap);DeleteDC(self.dc);EndPaint(hwnd,&ps);return 0;
        }
        case WM_NCDESTROY:self.window=nullptr;RemoveWindowSubclass(hwnd,proc,1);break;
        }
        return DefSubclassProc(hwnd,m,w,l);
    }
    static FIDString platform() { return kPlatformTypeHWND; }
#else
    OBJ_METHODS(View,CPluginView)
    DEFINE_INTERFACES
        DEF_INTERFACE(Linux::ITimerHandler)
    END_DEFINE_INTERFACES(CPluginView)
    REFCOUNT_METHODS(CPluginView)
    void PLUGIN_API onTimer() override {
        if(!display) return;
        while(XPending(display)) {
            XEvent e;XNextEvent(display,&e);
            if(e.type==ButtonPress && e.xbutton.button==1) down(e.xbutton.x,e.xbutton.y);
            if(e.type==MotionNotify) move(e.xmotion.x);
            if(e.type==ButtonRelease) up();
        }
        poll();dc=cairo_create(surface);cairo_push_group(dc);
        cairo_select_font_face(dc,"DejaVu Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
        cairo_set_font_size(dc,14);paint();
        cairo_pop_group_to_source(dc);cairo_paint(dc);cairo_destroy(dc);
        cairo_surface_flush(surface);XFlush(display);
    }
    static FIDString platform() { return kPlatformTypeX11EmbedWindowID; }
#endif
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
        return type && !std::strcmp(type,platform())?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent,FIDString type) override {
        if(window || !parent || isPlatformTypeSupported(type)!=kResultTrue) return kResultFalse;
#ifdef _WIN32
        window=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_NOTIFY,0,0,width,height,
            static_cast<HWND>(parent),nullptr,nullptr,nullptr);
        if(!window || !SetWindowSubclass(window,proc,1,reinterpret_cast<DWORD_PTR>(this))) {
            if(window) DestroyWindow(window);
            window=nullptr;return kResultFalse;
        }
        SetTimer(window,1,40,nullptr);
#else
        loop=FUnknownPtr<Linux::IRunLoop>(plugFrame);
        if(!loop || !(display=XOpenDisplay(nullptr))) return kResultFalse;
        window=XCreateSimpleWindow(display,reinterpret_cast<Window>(parent),0,0,width,height,0,0,bg);
        XSelectInput(display,window,ExposureMask|ButtonPressMask|ButtonReleaseMask|Button1MotionMask);
        unsigned long info[]={0,1};
        auto atom=XInternAtom(display,"_XEMBED_INFO",False);
        XChangeProperty(display,window,atom,atom,32,PropModeReplace,reinterpret_cast<unsigned char*>(info),2);
        surface=cairo_xlib_surface_create(display,window,DefaultVisual(display,DefaultScreen(display)),width,height);
        XMapWindow(display,window);XFlush(display);
        if(loop->registerTimer(this,40)!=kResultOk) {loop=nullptr;removed();return kResultFalse;}
#endif
        return CPluginView::attached(parent,type);
    }
    tresult PLUGIN_API removed() override {
        up();
#ifdef _WIN32
        if(window) DestroyWindow(window);
#else
        if(loop && display) loop->unregisterTimer(this);
        loop=nullptr;
        if(surface) cairo_surface_destroy(surface);
        if(display) {XDestroyWindow(display,window);XCloseDisplay(display);}
        surface=nullptr;display=nullptr;
#endif
        window=0;return CPluginView::removed();
    }
    ~View() override {if(window) removed();}
};
inline IPlugView* PLUGIN_API AnalyzerController::createView(FIDString name) {
    return name && !std::strcmp(name,ViewType::kEditor)?new View(this):nullptr;
}
}
