// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Decode the same resources that the Android launch activities supply.
#include "atlas_paint.hpp"
#include "resource.hpp"
#include "map_pixels.hpp"
namespace desktop {
#ifndef TERMINA_BOOT
extern "C" __declspec(dllexport) bool loadPaper(unsigned* pixels,int w,int h){
    Artwork sheet;
    if(!sheet.image||sheet.image->GetWidth()!=unsigned(w)||sheet.image->GetHeight()!=unsigned(h))return false;
    Rect bounds(0,0,w,h);BitmapData src{};
    if(sheet.image->LockBits(&bounds,ImageLockModeRead,PixelFormat32bppARGB,&src)!=Ok)return false;
    for(int y=0;y<h;y++){
        const auto* line=(unsigned*)((BYTE*)src.Scan0+y*src.Stride);
        for(int x=0;x<w;x++){
            auto p=line[x];*pixels++=(p&0xff00ff00)|((p&255)<<16)|((p>>16)&255);
        }
    }
    sheet.image->UnlockBits(&src);
    return true;
}
#else
// Mirrors the primitive snapshot in mm_atlas.hpp. The game owns all live
// inventory data and validates all travel requests in MmAtlas::request.
struct Atlas {
    enum {Mode,Owls,Area,Maps,Cursor,Choice,Day,Minute,Capacity,Life,MagicMax,Magic,Fairies,Hud,Scene,Slot,Restored,Count};
    struct Place {int region;float x,y,previewX,previewY,previewWidth;const wchar_t* name;const wchar_t* detail;};
    static constexpr Place places[]={
#include "places.inc"
    };
    HWND layer{};
    HDC dc{};
    HBITMAP bitmap{};
    HGDIOBJ old{};
    BYTE* memory{};
    int w{},h{};
    float offsetX=0,offsetY=0,viewportW=0,viewportH=0;
    std::array<int,Count> last{};
    POINT location{},drag{};
    bool byTouch=false,multi=false;float pinch=1;bool pinching=false;
    float zoom=1,cx=.5f,cy=.5f;
    bool down{},moved{};
    int focus=-1,filter{},slot=-1;
    unsigned held{},pressed{};
    static constexpr int placesCount=int(std::size(places));
    std::array<PointF,16> pins{};
    std::wstring section;
    std::filesystem::path pinFile=home()/L"map.ini";
    void loadPins(int index){
        slot=index;section=L"Slot"+std::to_wstring(index);
        for(int i=0;i<16;i++){
            unsigned value=GetPrivateProfileIntW(section.c_str(),std::to_wstring(i).c_str(),0,pinFile.c_str());
            pins[i]={float(value&65535)/10000.f,float((value>>16)&65535)/10000.f};
            // A separate bit preserves pins at the left edge. Zero still
            // means unused, including for existing profiles.
            if((value&(1u<<30))!=0)pins[i].Y=float((value>>16)&16383)/10000.f;
            if(!value||pins[i].X>1||pins[i].Y>1)pins[i]={-1,-1};
        }
    }
    void pin(float x,float y,RectF chart){
        if(slot<0||slot>2||!(x>=0&&x<=1&&y>=0&&y<=1))return;
        int index=-1;
        for(int i=0;i<16;i++){
            if(pins[i].X<0){if(index<0)index=i;continue;}
            if(std::hypot((pins[i].X-x)*chart.Width,(pins[i].Y-y)*chart.Height)*zoom<23){
                x=y=-1;index=i;break;
            }
        }
        if(index<0)return;
        int value=x>=0?((int(std::round(y*10000))<<16)|int(std::round(x*10000))):0;
        if(x>=0 && (value&65535)==0)value|=1<<30;
        if(WritePrivateProfileStringW(section.c_str(),std::to_wstring(index).c_str(),
            std::to_wstring(value).c_str(),pinFile.c_str())){
            pins[index]={x,y};focus=x>=0?placesCount+index:-1;
            if(x>=0&&filter==1)filter=0;
        }
    }
    std::unique_ptr<Artwork> sheet;
    MapPixels mapPixels;
    struct Patch {int bit,resource,x,y,width,height;};
    static constexpr Patch patches[]={
#include "map_layers.inc"
    };
    // The inactive pixels stay in the tile, allowing the same operation to
    // restore winter or poison after a rewind. Never accumulate map variants.
    std::unique_ptr<Artwork> alternate[std::size(patches)];
    bool flipped[std::size(patches)]{};
    bool prepareSheet(int flags){
        if(!sheet)sheet=std::make_unique<Artwork>();
        if(!sheet->image || sheet->image->GetWidth()!=3840 || sheet->image->GetHeight()!=2160)return false;
        for(size_t i=0;i<std::size(patches);++i){
            const auto& p=patches[i];
            const bool enabled=(flags&p.bit)!=0;
            if(flipped[i]==enabled)continue;
            auto& tile=alternate[i];
            if(!tile)tile=std::make_unique<Artwork>(p.resource);
            if(!tile->image || int(tile->image->GetWidth())!=p.width || int(tile->image->GetHeight())!=p.height)return false;
            Rect src(0,0,p.width,p.height),dst(p.x,p.y,p.width,p.height);
            BitmapData a{},b{};
            constexpr UINT rw=ImageLockModeRead|ImageLockModeWrite;
            if(tile->image->LockBits(&src,rw,PixelFormat32bppARGB,&a)!=Ok)return false;
            if(sheet->image->LockBits(&dst,rw,PixelFormat32bppARGB,&b)!=Ok){
                tile->image->UnlockBits(&a);return false;
            }
            for(int y=0;y<p.height;++y){
                auto* row=static_cast<BYTE*>(a.Scan0)+y*a.Stride;
                std::swap_ranges(row,row+4*p.width,static_cast<BYTE*>(b.Scan0)+y*b.Stride);
            }
            sheet->image->UnlockBits(&b);
            tile->image->UnlockBits(&a);
            flipped[i]=enabled;
            mapPixels.key[2]=0;
        }
        return true;
    }
    void release(){
        if(dc){SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);dc=nullptr;}
    }
    ~Atlas(){release();if(layer)DestroyWindow(layer);}
    static std::wstring time(int minute){
        wchar_t label[32];swprintf(label,32,L"%d:%02d",(minute/60+11)%12+1,minute%60);return label;
    }
    void status(Graphics& g,const int* a,const int* cfg){
        AtlasBrush b(g);
        float scale=std::min(viewportW/1200.f,viewportH/720.f),width=viewportW/scale,height=viewportH/scale;
        g.ScaleTransform(scale,scale);
        if(a[Hud]&1){
            GraphicsPath heart;
            heart.AddBezier(0,11,-20,-2,-9,-16,0,-7);
            heart.AddBezier(0,-7,9,-16,20,-2,0,11);heart.CloseFigure();
            LinearGradientBrush red(Point(0,-12),Point(0,12),Color(0xffff6553),Color(0xffdd0616));
            Pen rim(Color(0xfff8f3e8),2.5f),edge(Color(0x8a150a0e),6.f);
            SolidBrush empty(Color(0xff541b25)),light(Color(0xbbffffff));
            int total=std::clamp(a[Capacity]/16,0,20);
            for(int i=0;i<total;i++){
                auto restore=g.Save();
                g.TranslateTransform(39+32*(i%10),35+32*(i/10));g.ScaleTransform(1.18f,1.18f);
                g.DrawPath(&edge,&heart);g.FillPath(&empty,&heart);
                int n=a[Life]-16*i;
                if(n>0){
                    auto clip=g.Save();
                    if(n<=8)g.SetClip(Rect(-14,-14,14,n<=4?14:28));
                    else if(n<=12)g.ExcludeClip(Rect(0,-14,14,14));
                    g.FillPath(&red,&heart);g.FillEllipse(&light,-7.3f,-7.3f,4.6f,4.6f);
                    g.Restore(clip);
                }
                g.DrawPath(&rim,&heart);g.Restore(restore);
            }
            if(a[MagicMax]==48||a[MagicMax]==96){
                float bar=a[MagicMax]==96?315:157,y=total>10?101:69;
                b.box(22,y-11,bar+6,27,0x99321c16,7);
                b.box(23,y-12,bar+4,24,b.Light,6);
                b.box(26,y-9,bar-2,18,0xff13231c,4);
                float amount=(bar-8)*std::clamp(float(a[Magic])/a[MagicMax],0.f,1.f);
                if(amount>0){
                    // GDI+ repeats a linear gradient outside its endpoints. Cover
                    // the full fill height so the bottom never wraps to bright green.
                    LinearGradientBrush green(PointF(29,y-6),PointF(29,y+6),Color(0xff86ff45),Color(0xff08bc2c));
                    g.FillRectangle(&green,29.f,y-6,amount,12.f);
                }
            }
        }
        bool top=(a[Hud]&16)!=0;
        float radarWidth=600*.00435f*cfg[k_mapSize],radar=528*.00435f*cfg[k_mapSize],mapTop=top?24:height-24-radar;
        if(!(a[Hud]&8))return;
        int day=std::clamp(a[Day],1,3)-1;
        bool sun=a[Minute]>=360&&a[Minute]<1080;
        if(cfg[k_sideClock]){
            float k=.5f+cfg[k_clockSize]/100.f;
            float y=top?mapTop+radar+23*k:mapTop-23*k;
            if(!(a[Hud]&4))y=top?25*k:height-25*k;
            g.TranslateTransform(width-24-std::max(69*k,radarWidth/2),y);g.ScaleTransform(k,k);
            b.box(-65,-16,130,32,0xd6231512,16,b.Gold,1.2f);
            b.disc(-46,0,7,b.Gold);
            if(!sun)b.disc(-43,-3,6,b.Ink);
            else{
                auto old=g.Save();g.TranslateTransform(-46,0);
                for(int i=0;i<8;i++){b.line(0,-9,0,-11,b.Gold,1.7f);g.RotateTransform(45);}
                g.Restore(old);
            }
            b.label(time(a[Minute]),-8,-1,19,51);
            for(int i=0;i<3;i++)b.disc(29+10*i,0,i==day?4:2.7f,i==day?0xffffd667:0xff978573);
        }else{
            float k=std::min((width-2*(!top&&(a[Hud]&4)?radarWidth+36:170))/438.f,cfg[k_clockSize]/50.f);
            g.TranslateTransform(width/2,height-27*k);g.ScaleTransform(k,k);
            b.box(-205,-10,410,25,0x800e080c,9);
            b.box(-204,-12,408,24,b.Ink,9,0xffffdda1,1.6f);
            for(int i=0;i<3;i++){
                float x=-198+i*132;
                b.box(x,-7,66,14,i==day?0xffe9ae53:0xffa07b4a,2);
                b.box(x+66,-7,66,14,i==day?0xff5667a6:0xff3e486c,2);
                for(int j=1;j<=3;j++)b.line(x+j*33,3,x+j*33,7,0xc7ffefca,1.2f);
                b.box(x+45,-10,42,20,i==day?0xff603525:0xff312427,7);
                b.label(std::array{L"1st",L"2nd",L"3rd"}[i],x+66,-1,15,34,i==day?0xffffdf94:b.Light);
                if(i)b.line(x,-10,x,10,b.Gold,2);
            }
            for(int i:{-1,1}){
                auto old=g.Save();g.TranslateTransform(i*205,0);g.RotateTransform(45);
                b.box(-8,-8,16,16,b.Ink,2,b.Gold,1.7f);b.box(-3,-3,6,6,b.Light,1);g.Restore(old);
            }
            float now=-198+132*(day+((a[Minute]+1080)%1440)/1440.f),pos=std::clamp(now,-163.f,163.f);
            b.box(pos-47,-51,94,33,0xef231615,12,b.Gold,1.4f);
            b.light(pos-28,-34,sun,.74f);
            b.label(time(a[Minute]),pos+10,-35,20,57);
            g.TranslateTransform(now,-14);g.RotateTransform(45);
            b.box(-6,-6,12,12,0xffff5537,1,0xff391410,2);
            b.box(-2.4f,-2.4f,4.8f,4.8f,0xffffecba,1);
        }
    }
    std::unique_ptr<Bitmap> backdrop;
    #include "atlas_chart.inc.hpp"
    int update(HWND parent,const int* data,const int* cfg,const int* owl,int wheel,bool force,unsigned buttons=0,const Gesture* touch=nullptr){
        RECT bounds{};GetClientRect(parent,&bounds);
        POINT at{};ClientToScreen(parent,&at);
        if(!data||(!data[Mode]&&!(data[Hud]&9))||IsIconic(parent)||bounds.right<32||bounds.bottom<32){
            if(layer && IsWindowVisible(layer))ShowWindow(layer,SW_HIDE);
            last={};held=pressed=0;activeDirection=0;down=pinching=false;return -2;
        }
        if(data[Mode]&&!prepareSheet(data[Restored]))return -2;
        if(!layer)layer=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,
            L"STATIC",L"",WS_POPUP,0,0,1,1,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!layer)return -2;
        // Preserve fractional pixels at both edges, including a 405px
        // game view centred in a 720px square. Only the native HWND snaps.
        float span=TerminaScreen::span(bounds.right,bounds.bottom,cfg[k_expand]);
        float scale=std::min(bounds.right/span,bounds.bottom/240.f);
        float vw=span*scale,vh=240*scale;
        float ox=std::max(0.f,(bounds.right-vw)*.5f),oy=std::max(0.f,(bounds.bottom-vh)*.5f);
        bool fresh=!dc||vw!=viewportW||vh!=viewportH||offsetX!=ox-int(ox)||offsetY!=oy-int(oy);
        viewportW=vw;viewportH=vh;
        offsetX=ox-int(ox);offsetY=oy-int(oy);
        at.x+=int(ox);at.y+=int(oy);
        bounds.right-=2*int(ox);bounds.bottom-=2*int(oy);
        fresh|=w!=bounds.right||h!=bounds.bottom;
        if(fresh){
            release();w=bounds.right;h=bounds.bottom;
            BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
            dc=CreateCompatibleDC(nullptr);
            bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&memory,nullptr,0);
            if(!bitmap){DeleteDC(dc);dc=nullptr;return -2;}
            old=SelectObject(dc,bitmap);
        }
        POINT mouse{};GetCursorPos(&mouse);mouse.x-=at.x;mouse.y-=at.y;
        pressed=buttons&~held;held=buttons;
        bool press=data[Mode]&&GetForegroundWindow()==parent&&(GetAsyncKeyState(VK_LBUTTON)&0x8000);
        if(data[Mode]&&touch&&(touch->fingers||byTouch)){
            POINT client{};ClientToScreen(parent,&client);
            mouse={touch->to.x+client.x-at.x,touch->to.y+client.y-at.y};
            press=touch->fingers!=0;
            if(press&&(!byTouch||multi!=(touch->fingers>1)))drag=mouse;
            byTouch=press;multi=touch->fingers>1;pinch=touch->factor;
        }else {byTouch=multi=false;pinch=1;}
        // Do not upload a desktop-sized bitmap on every 30/60 Hz tick.
        if(!fresh&&!pressed&&!(held&0xffff30f0u)&&!force&&!wheel&&!press&&!down&&at.x==location.x&&at.y==location.y&&
            std::equal(last.begin(),last.end(),data)&&IsWindowVisible(layer))return -1;
        location=at;int result=-1;
        {
            Bitmap target(w,h,4*w,PixelFormat32bppPARGB,memory);Graphics g(&target);
            g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            g.Clear(Color(0u));
            if(data[Mode]){
                g.TranslateTransform(offsetX,offsetY);
                result=chart(g,data,owl,mouse,wheel,press);
            }else{
                // HUD paths snap to the game's integer pixel origin.
                status(g,data,cfg);
            }
        }
        SIZE size{w,h};POINT origin{};BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        if(!UpdateLayeredWindow(layer,nullptr,&at,&size,dc,&origin,0,&blend,ULW_ALPHA)){
            ShowWindow(layer,SW_HIDE);return -2;
        }
        std::copy_n(data,Count,last.begin());
        if(!IsWindowVisible(layer))ShowWindow(layer,SW_SHOWNOACTIVATE);
        return result;
    }
};
extern "C" __declspec(dllexport) int displayAtlas(HWND window,const int* data,const int* cfg,const int* owl,int wheel,bool force,unsigned buttons=0,const Gesture* touch=nullptr){
    static std::unique_ptr<Atlas> overlay;
    if(!window){overlay.reset();return -2;}
    if(!overlay)overlay=std::make_unique<Atlas>();
    return overlay->update(window,data,cfg,owl,wheel,force,buttons,touch);
}
#endif
}
