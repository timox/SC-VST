#pragma once
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace timox::scfx::graphics {
constexpr COLORREF background=RGB(16,21,30), surface=RGB(25,34,47), field=RGB(38,51,67),
    ink=RGB(233,239,243), quiet=RGB(168,185,196), accent=RGB(102,224,193), grid=RGB(66,86,99);
inline void fill(HDC dc,RECT rect,COLORREF color) {
    SetDCBrushColor(dc,color);
    FillRect(dc,&rect,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
inline void button(const DRAWITEMSTRUCT& d,bool selected) {
    const auto dc=d.hDC; const int saved=SaveDC(dc);
    auto rect=d.rcItem;
    fill(dc,rect,d.itemState&ODS_SELECTED?grid:selected?accent:field);
    SetBkMode(dc,TRANSPARENT); SetTextColor(dc,selected?background:ink);
    wchar_t text[100]{}; GetWindowTextW(d.hwndItem,text,100);
    DrawTextW(dc,text,-1,&rect,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    if (d.itemState&ODS_FOCUS) {InflateRect(&rect,-3,-3);DrawFocusRect(dc,&rect);}
    RestoreDC(dc,saved);
}
inline void modRow(const DRAWITEMSTRUCT& d,const std::wstring& label,const std::wstring& source,
                   bool selected,bool active,double base,double value) {
    auto dc=d.hDC; const int saved=SaveDC(dc);
    auto r=d.rcItem;
    const int w=r.right-r.left,h=r.bottom-r.top;
    fill(dc,r,selected?RGB(31,69,72):surface);
    if(selected) fill(dc,{0,0,4,h},accent);
    SetBkMode(dc,TRANSPARENT);
    auto text=[&](int x,int end,const std::wstring& s,COLORREF color){
        RECT box{x,0,end,h};
        SetTextColor(dc,color);
        DrawTextW(dc,s.c_str(),-1,&box,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    };
    text(9,w*36/100,label,ink);
    text(w*37/100,w*67/100,source,active?accent:quiet);
    const int left=w*69/100, right=w-10, y=h/2;
    const int tick=left+int(base*(right-left));
    fill(dc,{left,y-2,right,y+2},grid);
    fill(dc,{left,y-2,left+int(value*(right-left)),y+2},active?accent:quiet);
    fill(dc,{tick-1,y-5,tick+2,y+5},RGB(255,182,105));
    if(d.itemState&ODS_FOCUS) DrawFocusRect(dc,&r);
    RestoreDC(dc,saved);
}
inline void step(const DRAWITEMSTRUCT& d,unsigned level) {
    auto dc=d.hDC;const int saved=SaveDC(dc);
    auto r=d.rcItem;
    fill(dc,r,field);
    const auto floor=r.bottom*2/3;
    if(level) fill(dc,{2,floor-(floor-2)*LONG(level)/4,r.right-2,floor},accent);
    r.top=floor;
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,(d.CtlID-430)%4?quiet:ink);
    DrawTextW(dc,std::to_wstring(d.CtlID-429).c_str(),-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    if(d.itemState&ODS_FOCUS) DrawFocusRect(dc,&d.rcItem);
    RestoreDC(dc,saved);
}
inline void radar(const DRAWITEMSTRUCT& d,const std::vector<std::wstring>& labels,
                  const std::vector<double>& values) {
    const auto count=static_cast<unsigned>(std::min(labels.size(),values.size()));
    if (!count) return;
    const auto dc=d.hDC; const int saved=SaveDC(dc);
    const auto rect=d.rcItem;
    fill(dc,rect,surface);
    const int width=rect.right-rect.left,height=rect.bottom-rect.top;
    const int cx=(rect.left+rect.right)/2,cy=(rect.top+rect.bottom)/2;
    const int radius=std::max(1,std::min(width*27/100,height*34/100));
    auto point=[&](unsigned axis,double distance) {
        const double angle=6.283185307179586*axis/count-1.5707963267948966;
        return POINT{cx+static_cast<LONG>(std::lround(distance*std::cos(angle))),
                     cy+static_cast<LONG>(std::lround(distance*std::sin(angle)))};
    };
    SelectObject(dc,GetStockObject(DC_PEN));SelectObject(dc,GetStockObject(NULL_BRUSH));
    SetDCPenColor(dc,grid);
    std::vector<POINT> pts(count);
    for (int ring=1;ring<=4;++ring) {
        const int distance=radius*ring/4;
        if (count<3) Ellipse(dc,cx-distance,cy-distance,cx+distance,cy+distance);
        else {
            for(unsigned i=0;i<count;++i) pts[i]=point(i,distance);
            Polygon(dc,pts.data(),static_cast<int>(count));
        }
    }
    for(unsigned i=0;i<count;++i) {
        auto end=point(i,radius);
        MoveToEx(dc,cx,cy,nullptr);LineTo(dc,end.x,end.y);
        pts[i]=point(i,radius*std::clamp(values[i],0.,1.));
    }
    SetDCPenColor(dc,accent);SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,RGB(34,90,85));
    if (count>=3) Polygon(dc,pts.data(),static_cast<int>(count));
    else for(unsigned i=0;i<count;++i) {MoveToEx(dc,cx,cy,nullptr);LineTo(dc,pts[i].x,pts[i].y);}
    SetDCBrushColor(dc,accent);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink);
    for(unsigned i=0;i<count;++i) {
        Ellipse(dc,pts[i].x-3,pts[i].y-3,pts[i].x+4,pts[i].y+4);
        auto at=point(i,radius+height*10/100);
        const int half=width/6;
        at.x=std::clamp<LONG>(at.x,rect.left+half,rect.right-half);
        RECT r{at.x-half,at.y-height/15,at.x+half,at.y+height/15};
        DrawTextW(dc,labels[i].c_str(),-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    }
    RestoreDC(dc,saved);
}
inline LRESULT slider(NMCUSTOMDRAW& cd) {
    if (cd.dwDrawStage==CDDS_PREPAINT) {
        fill(cd.hdc,cd.rc,background);
        return CDRF_NOTIFYITEMDRAW;
    }
    if (cd.dwDrawStage==CDDS_ITEMPREPAINT) {
        auto r=cd.rc;
        if (cd.dwItemSpec==TBCD_CHANNEL) {
            const LONG y=(r.top+r.bottom)/2;r.top=y-1;r.bottom=y+2;
            fill(cd.hdc,r,grid);
            auto slider=cd.hdr.hwndFrom;
            const auto lo=SendMessageW(slider,TBM_GETRANGEMIN,0,0);
            const auto hi=SendMessageW(slider,TBM_GETRANGEMAX,0,0);
            const auto value=SendMessageW(slider,TBM_GETPOS,0,0);
            if(hi>lo) {
                r.right=r.left+LONG((r.right-r.left)*(value-lo)/(hi-lo));
                fill(cd.hdc,r,accent);
            }
        } else if (cd.dwItemSpec==TBCD_THUMB) {
            InflateRect(&r,-1,-1);fill(cd.hdc,r,accent);
            if (GetFocus()==cd.hdr.hwndFrom) DrawFocusRect(cd.hdc,&r);
        }
        return CDRF_SKIPDEFAULT;
    }
    return CDRF_DODEFAULT;
}
}
