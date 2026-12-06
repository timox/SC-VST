#pragma once
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace timox::scfx::graphics {
constexpr COLORREF background=RGB(20,25,32), surface=RGB(30,38,47), field=RGB(39,49,60),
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
        } else if (cd.dwItemSpec==TBCD_THUMB) {
            InflateRect(&r,-1,-1);fill(cd.hdc,r,accent);
            if (GetFocus()==cd.hdr.hwndFrom) DrawFocusRect(cd.hdc,&r);
        }
        return CDRF_SKIPDEFAULT;
    }
    return CDRF_DODEFAULT;
}
}
