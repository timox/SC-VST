#pragma once
#ifdef _WIN32
#include <commctrl.h>
#else
#include <cairo/cairo-xlib.h>
#include <X11/Xatom.h>
#endif
namespace timox::ui {
using namespace Steinberg;
class Panel : public CPluginView
#ifndef _WIN32
    ,public Linux::ITimerHandler
#endif
{
protected:
    const int width,height;
    static constexpr int bg=0x10151e,panel=0x1a2534,track=0x344356,ink=0xeaf0f6,
                         muted=0xabbccc,mint=0x65e3c2,amber=0xffbc75;
    bool dragging=false;
    virtual void down(int,int)=0;
    virtual void up()=0;
    virtual void move(int)=0;
    virtual void paint()=0;
    virtual void poll()=0;
    virtual void closing() {}
    Panel(int w,int h):width(w),height(h) {rect={0,0,w,h};}
#ifdef _WIN32
    HWND window=nullptr;
    HDC dc=nullptr;
    static COLORREF color(int c) {return RGB(c>>16,(c>>8)&255,c&255);}
    void box(int x,int y,int w,int h,int c) {
        RECT r{x,y,x+w,y+h};SetDCBrushColor(dc,color(c));
        FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    void text(int x,int y,const std::string& str,int c=ink) {
        auto count=MultiByteToWideChar(CP_UTF8,0,str.data(),int(str.size()),nullptr,0);
        std::wstring w(count,L' ');
        MultiByteToWideChar(CP_UTF8,0,str.data(),int(str.size()),w.data(),count);
        SetTextColor(dc,color(c));TextOutW(dc,x,y-14,w.data(),count);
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
public:
#ifdef _WIN32
    static LRESULT CALLBACK proc(HWND hwnd,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR ref) {
        auto& self=*reinterpret_cast<Panel*>(ref);
        const int width=self.width,height=self.height;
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
    OBJ_METHODS(Panel,CPluginView)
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
        up();closing();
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
};
}
