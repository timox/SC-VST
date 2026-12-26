#pragma once
namespace timox::probe {
// Native parent for the hosted editor. Delegate X11 event-loop registration
// to the outer VST3 host, while keeping resize requests local to this window.
struct EditorWindow final : IPlugFrame {
    std::shared_ptr<Guest> owner;
    IPtr<IPlugView> view;
    IPtr<IPlugFrame> outer;
    bool attached=false;
#ifdef _WIN32
    HWND window=nullptr;
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
        if(m==WM_CLOSE) {ShowWindow(h,SW_HIDE);return 0;}
        return DefSubclassProc(h,m,w,l);
    }
#else
    Display* display=nullptr;
    Window window=0;
    Atom closeAtom=0;
#endif
    tresult PLUGIN_API queryInterface(const TUID id,void** p) override {
        *p=nullptr;
        if(FUnknownPrivate::iidEqual(id,IPlugFrame::iid) || FUnknownPrivate::iidEqual(id,FUnknown::iid)) {
            *p=static_cast<IPlugFrame*>(this);return kResultOk;
        }
#ifndef _WIN32
        if(outer && FUnknownPrivate::iidEqual(id,Linux::IRunLoop::iid)) return outer->queryInterface(id,p);
#endif
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override {return 1;}
    uint32 PLUGIN_API release() override {return 1;}
    tresult PLUGIN_API resizeView(IPlugView* target,ViewRect* r) override {
        if(!window || target!=view.get() || !r || r->getWidth()<1 || r->getHeight()<1) return kResultFalse;
#ifdef _WIN32
        RECT bounds{0,0,r->getWidth(),r->getHeight()};
        AdjustWindowRect(&bounds,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,FALSE);
        SetWindowPos(window,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,
                     SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
#else
        XResizeWindow(display,window,r->getWidth(),r->getHeight());XFlush(display);
#endif
        return attached?target->onSize(r):kResultOk;
    }
    void close() {
        if(attached) view->removed();
        if(view) view->setFrame(nullptr);
        view=nullptr;attached=false;
#ifdef _WIN32
        if(window) DestroyWindow(window);
#else
        if(display) {
            if(window) XDestroyWindow(display,window);
            XCloseDisplay(display);display=nullptr;
        }
#endif
        window=0;owner.reset();outer=nullptr;
    }
    ~EditorWindow() {close();}
    void poll() {
        if(!window) return;
#ifdef _WIN32
        if(!IsWindowVisible(window)) close();
#else
        while(display && XPending(display)) {
            XEvent e;XNextEvent(display,&e);
            if(e.type==ClientMessage && Atom(e.xclient.data.l[0])==closeAtom) close();
        }
#endif
    }
    bool open(std::shared_ptr<Guest> guest,IPlugFrame* frame) {
        close();owner=guest;outer=frame;
        view=owned(guest->controller->createView(ViewType::kEditor));
        ViewRect rect{};
        if(!view || view->getSize(&rect)!=kResultOk) {close();return false;}
#ifdef _WIN32
        window=CreateWindowExW(0,L"STATIC",L"SC Probe  /  VST3",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,
            CW_USEDEFAULT,CW_USEDEFAULT,400,300,nullptr,nullptr,nullptr,nullptr);
        if(!window || !SetWindowSubclass(window,proc,1,0)) {close();return false;}
        ShowWindow(window,SW_SHOW);
        auto platform=kPlatformTypeHWND;
#else
        display=XOpenDisplay(nullptr);
        if(!display) {close();return false;}
        window=XCreateSimpleWindow(display,DefaultRootWindow(display),20,20,400,300,0,0,0);
        XStoreName(display,window,("SC Probe / "+guest->name).c_str());
        closeAtom=XInternAtom(display,"WM_DELETE_WINDOW",False);
        XSetWMProtocols(display,window,&closeAtom,1);
        XMapWindow(display,window);XSync(display,False);
        auto platform=kPlatformTypeX11EmbedWindowID;
#endif
        view->setFrame(this);
        if(resizeView(view,&rect)!=kResultOk ||
           view->attached(reinterpret_cast<void*>(window),platform)!=kResultOk) {close();return false;}
        attached=true;
        return true;
    }
};
}
