// The GDI drawing calls of the menus (host/menu_renderer.h), done in software on Linux, so the same renderer source
// draws the same screens on both systems: a 32-bit top-down bitmap selected into a drawing context, fonts (FreeType,
// host/linux/font_rasterizer.h), solid and dashed pens, solid brushes, ellipses, rounded and plain rectangles, filled
// polygons and lines. Shapes are not antialiased and text is, as GDI draws them. Only what the renderer calls is here,
// with GDI's meaning: a shape's right and bottom edges are outside it, a line leaves out its last pixel, a null pen
// makes a rectangle one pixel smaller, colours are 0x00BBGGRR and pixels 0x00RRGGBB.
#pragma once
#include "host/linux/font_rasterizer.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

using BYTE=std::uint8_t;
using LONG=std::int32_t;
using UINT=unsigned;
using COLORREF=std::uint32_t;
struct POINT {LONG x=0,y=0;};
struct SIZE {LONG cx=0,cy=0;};
constexpr COLORREF RGB(BYTE r,BYTE g,BYTE b) {return COLORREF(r)|COLORREF(g)<<8|COLORREF(b)<<16;}
#ifndef FALSE
#define FALSE 0
#endif

struct BITMAPINFOHEADER {std::uint32_t biSize=0;LONG biWidth=0,biHeight=0;std::uint16_t biPlanes=0,biBitCount=0;std::uint32_t biCompression=0;};
struct BITMAPINFO {BITMAPINFOHEADER bmiHeader;};
enum : unsigned {BI_RGB=0,DIB_RGB_COLORS=0,FW_NORMAL=400,DEFAULT_CHARSET=1,OUT_DEFAULT_PRECIS=0,CLIP_DEFAULT_PRECIS=0,ANTIALIASED_QUALITY=4,DEFAULT_PITCH=0};
enum : int {TRANSPARENT=1,OPAQUE=2,PS_SOLID=0,PS_DASH=1};
enum StockObject {NULL_BRUSH,BLACK_BRUSH,WHITE_BRUSH,NULL_PEN,BLACK_PEN};

struct GdiObject {
    enum class Kind {Bitmap,Font,Pen,Brush} kind;
    bool stock=false;
    explicit GdiObject(Kind k):kind(k) {}
    virtual ~GdiObject()=default;
};
struct GdiBitmap final : GdiObject {
    unsigned width=0,height=0;std::vector<std::uint32_t> pixels;
    GdiBitmap(unsigned w,unsigned h):GdiObject(Kind::Bitmap),width(w),height(h),pixels(std::size_t(w)*h) {}
};
struct GdiFont final : GdiObject {
    font_rasterizer::Font font;
    explicit GdiFont(int pixels):GdiObject(Kind::Font),font(pixels) {}
};
struct GdiPen final : GdiObject {
    int style=PS_SOLID,width=1;COLORREF colour=0;bool none=false;
    GdiPen(int s,int w,COLORREF c,bool n=false):GdiObject(Kind::Pen),style(s),width(std::max(w,1)),colour(c),none(n) {}
};
struct GdiBrush final : GdiObject {
    COLORREF colour=0;bool none=false;
    GdiBrush(COLORREF c,bool n=false):GdiObject(Kind::Brush),colour(c),none(n) {}
};
using HGDIOBJ=GdiObject*;
using HBITMAP=GdiBitmap*;
using HFONT=GdiFont*;
using HPEN=GdiPen*;
using HBRUSH=GdiBrush*;

inline HGDIOBJ GetStockObject(StockObject which) {
    static GdiBrush null_brush{0,true},black_brush{RGB(0,0,0)},white_brush{RGB(255,255,255)};
    static GdiPen null_pen{PS_SOLID,1,0,true},black_pen{PS_SOLID,1,RGB(0,0,0)};
    for(GdiObject* o:std::initializer_list<GdiObject*>{&null_brush,&black_brush,&white_brush,&null_pen,&black_pen})o->stock=true;
    switch(which) {
    case NULL_BRUSH:return &null_brush;
    case BLACK_BRUSH:return &black_brush;
    case WHITE_BRUSH:return &white_brush;
    case NULL_PEN:return &null_pen;
    case BLACK_PEN:return &black_pen;
    }
    return nullptr;
}

struct GdiDc {
    GdiBitmap* bitmap=nullptr;GdiFont* font=nullptr;
    GdiPen* pen=static_cast<GdiPen*>(GetStockObject(BLACK_PEN));
    GdiBrush* brush=static_cast<GdiBrush*>(GetStockObject(WHITE_BRUSH));
    COLORREF text=RGB(0,0,0),background=RGB(255,255,255);int mode=OPAQUE;POINT at{};
};
using HDC=GdiDc*;

inline HDC CreateCompatibleDC(HDC) {return new GdiDc;}
inline int DeleteDC(HDC dc) {delete dc;return 1;}
inline int DeleteObject(HGDIOBJ object) {if(object && !object->stock)delete object;return 1;}
inline HBITMAP CreateDIBSection(HDC,const BITMAPINFO* info,unsigned,void** bits,void*,unsigned) {
    const auto& h=info->bmiHeader;
    if(h.biBitCount!=32 || h.biCompression!=BI_RGB || h.biWidth<=0 || h.biHeight>=0)return nullptr; // 32-bit top-down only.
    auto* bitmap=new GdiBitmap(unsigned(h.biWidth),unsigned(-h.biHeight));
    *bits=bitmap->pixels.data();
    return bitmap;
}
inline HFONT CreateFontA(int height,int,int,int,int,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,const char*) {
    return new GdiFont(std::abs(height)); // A negative height is the characters' height, as the renderer asks.
}
inline HPEN CreatePen(int style,int width,COLORREF colour) {return new GdiPen(style,width,colour);}
inline HBRUSH CreateSolidBrush(COLORREF colour) {return new GdiBrush(colour);}
inline HGDIOBJ SelectObject(HDC dc,HGDIOBJ object) {
    if(!dc || !object)return nullptr;
    HGDIOBJ old=nullptr;
    switch(object->kind) {
    case GdiObject::Kind::Bitmap:old=dc->bitmap;dc->bitmap=static_cast<GdiBitmap*>(object);break;
    case GdiObject::Kind::Font:old=dc->font;dc->font=static_cast<GdiFont*>(object);break;
    case GdiObject::Kind::Pen:old=dc->pen;dc->pen=static_cast<GdiPen*>(object);break;
    case GdiObject::Kind::Brush:old=dc->brush;dc->brush=static_cast<GdiBrush*>(object);break;
    }
    return old;
}
inline int SetBkMode(HDC dc,int mode) {const int old=dc->mode;dc->mode=mode;return old;}
inline COLORREF SetBkColor(HDC dc,COLORREF colour) {const COLORREF old=dc->background;dc->background=colour;return old;}
inline COLORREF SetTextColor(HDC dc,COLORREF colour) {const COLORREF old=dc->text;dc->text=colour;return old;}

namespace gdi_drawing {
inline std::uint32_t pixel(COLORREF c) {return (c&0xFFu)<<16|(c&0xFF00u)|(c>>16&0xFFu);}
inline void put(HDC dc,int x,int y,COLORREF c) {
    auto* b=dc->bitmap;
    if(!b || x<0 || y<0 || x>=int(b->width) || y>=int(b->height))return;
    b->pixels[std::size_t(y)*b->width+std::size_t(x)]=pixel(c);
}
// A shape given by its signed distance from its outline (negative inside) over a box of pixels: filled with the
// brush, its outline drawn with the pen (`along`: how far along the outline a pixel is, for dashes).
template<class Distance,class Along>
void shape(HDC dc,int x0,int y0,int x1,int y1,Distance distance,Along along) {
    const GdiPen& pen=*dc->pen;const GdiBrush& brush=*dc->brush;
    const double half=pen.none?0.0:pen.width/2.0+0.2;
    for(int y=y0-pen.width;y<=y1+pen.width;++y)for(int x=x0-pen.width;x<=x1+pen.width;++x) {
        const double d=distance(x+0.5,y+0.5);
        if(!pen.none && std::abs(d)<=half) {
            if(pen.style!=PS_DASH || std::fmod(along(x+0.5,y+0.5),24.0)<18.0)put(dc,x,y,pen.colour);
            else if(!brush.none && d<=0)put(dc,x,y,brush.colour);
        } else if(!brush.none && d<=0)put(dc,x,y,brush.colour);
    }
}
// A rectangle with corners rounded by `radius` (0: square), from its outline's pixel centres.
inline void roundedBox(HDC dc,int left,int top,int right,int bottom,double radius) {
    const double cx=(left+right)/2.0,cy=(top+bottom)/2.0,hw=(right-left)/2.0-0.5,hh=(bottom-top)/2.0-0.5;
    radius=std::clamp(radius,0.0,std::min(hw,hh));
    shape(dc,left,top,right-1,bottom-1,[&](double x,double y) {
        const double qx=std::abs(x-cx)-(hw-radius),qy=std::abs(y-cy)-(hh-radius);
        return std::hypot(std::max(qx,0.0),std::max(qy,0.0))+std::min(std::max(qx,qy),0.0)-radius;
    },[&](double x,double y){return (std::atan2(y-cy,x-cx)+3.14159265)*(hw+hh)/2.0;});
}
}

inline int Ellipse(HDC dc,int left,int top,int right,int bottom) {
    const double cx=(left+right)/2.0,cy=(top+bottom)/2.0,rx=std::max((right-left)/2.0-0.5,0.5),ry=std::max((bottom-top)/2.0-0.5,0.5);
    gdi_drawing::shape(dc,left,top,right-1,bottom-1,[&](double x,double y) {
        return (std::hypot((x-cx)/rx,(y-cy)/ry)-1.0)*(rx+ry)/2.0;
    },[&](double x,double y){return (std::atan2(y-cy,x-cx)+3.14159265)*(rx+ry)/2.0;});
    return 1;
}
inline int RoundRect(HDC dc,int left,int top,int right,int bottom,int width,int height) {
    gdi_drawing::roundedBox(dc,left,top,right,bottom,(width+height)/4.0);
    return 1;
}
inline int Rectangle(HDC dc,int left,int top,int right,int bottom) {
    if(dc->pen->none) { // One pixel smaller each way, as GDI fills it.
        if(!dc->brush->none)
            for(int y=top;y<bottom-1;++y)for(int x=left;x<right-1;++x)gdi_drawing::put(dc,x,y,dc->brush->colour);
        return 1;
    }
    gdi_drawing::roundedBox(dc,left,top,right,bottom,0.0);
    return 1;
}
inline int Polygon(HDC dc,const POINT* points,int count) {
    if(count<3 || dc->brush->none)return 1;
    int y0=points[0].y,y1=points[0].y;
    for(int i=1;i<count;++i) {y0=std::min<int>(y0,points[i].y);y1=std::max<int>(y1,points[i].y);}
    std::vector<double> crossings;
    for(int y=y0;y<y1;++y) {
        const double sy=y+0.5;crossings.clear();
        for(int i=0;i<count;++i) {
            const POINT a=points[i],b=points[(i+1)%count];
            if((a.y<=sy)!=(b.y<=sy))crossings.push_back(a.x+(sy-a.y)*double(b.x-a.x)/double(b.y-a.y));
        }
        std::sort(crossings.begin(),crossings.end());
        for(std::size_t k=0;k+1<crossings.size();k+=2)
            for(int x=int(std::ceil(crossings[k]-0.5));x+0.5<crossings[k+1];++x)gdi_drawing::put(dc,x,y,dc->brush->colour);
    }
    return 1;
}
inline int MoveToEx(HDC dc,int x,int y,POINT* previous) {
    if(previous)*previous=dc->at;
    dc->at={x,y};
    return 1;
}
inline int LineTo(HDC dc,int x,int y) {
    const GdiPen& pen=*dc->pen;
    const POINT from=dc->at;dc->at={x,y};
    if(pen.none)return 1;
    if(pen.width<=1) { // A one-pixel line, its last pixel left out.
        int px=from.x,py=from.y;
        const int dx=std::abs(x-px),dy=-std::abs(y-py),sx=px<x?1:-1,sy=py<y?1:-1;
        int error=dx+dy;
        while(px!=x || py!=y) {
            gdi_drawing::put(dc,px,py,pen.colour);
            const int e2=2*error;
            if(e2>=dy) {error+=dy;px+=sx;}
            if(e2<=dx) {error+=dx;py+=sy;}
        }
        return 1;
    }
    // A wide line with round ends.
    const double ax=from.x+0.5,ay=from.y+0.5,bx=x+0.5,by=y+0.5,half=pen.width/2.0;
    const double lx=bx-ax,ly=by-ay,length2=lx*lx+ly*ly;
    for(int py=std::min<int>(from.y,y)-pen.width;py<=std::max<int>(from.y,y)+pen.width;++py)
        for(int px=std::min<int>(from.x,x)-pen.width;px<=std::max<int>(from.x,x)+pen.width;++px) {
            const double qx=px+0.5-ax,qy=py+0.5-ay;
            const double t=length2>0?std::clamp((qx*lx+qy*ly)/length2,0.0,1.0):0.0;
            if(std::hypot(qx-t*lx,qy-t*ly)<=half)gdi_drawing::put(dc,px,py,pen.colour);
        }
    return 1;
}
inline int GetTextExtentPoint32W(HDC dc,const wchar_t* text,int length,SIZE* size) {
    if(!dc->font) {*size={};return 0;}
    const std::u32string characters(reinterpret_cast<const char32_t*>(text),std::size_t(length));
    *size={dc->font->font.width(characters),dc->font->font.height()};
    return 1;
}
inline int TextOutW(HDC dc,int x,int y,const wchar_t* text,int length) {
    if(!dc->font || !dc->bitmap)return 0;
    static_assert(sizeof(wchar_t)==sizeof(char32_t),"Linux's wide characters are UTF-32");
    const std::u32string characters(reinterpret_cast<const char32_t*>(text),std::size_t(length));
    auto& font=dc->font->font;auto* b=dc->bitmap;
    if(dc->mode==OPAQUE) {
        const int w=font.width(characters),h=font.height();
        for(int py=y;py<y+h;++py)for(int px=x;px<x+w;++px)gdi_drawing::put(dc,px,py,dc->background);
    }
    font.draw(b->pixels.data(),b->width,b->height,x,y,characters,gdi_drawing::pixel(dc->text));
    return 1;
}
// The C library's thread-safe local time under the name the renderer uses.
inline int localtime_s(std::tm* out,const std::time_t* time) {return localtime_r(time,out)?0:1;}
