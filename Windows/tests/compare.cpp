// SPDX-License-Identifier: GPL-2.0-or-later
// Use the same RCDATA and compile options as the launcher, with a console main.
// Captures the real Win32 paint buffer, using fixed input and animation state.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cassert>
#include "menu.hpp"
#include "artwork.hpp"
using namespace desktop;
int main(){
    Gdi gdi;
    Menu menu;
    HWND w=CreateWindowW(L"STATIC",L"Viewport",WS_POPUP,0,0,1280,720,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    assert(w);
    menu.w=w;menu.installed=true;
    for(int i=0;i<OptionCount;++i)menu.prefs.v[i]=rows[i].base;
    bool bounds=std::getenv("CHECK_BOUNDS")!=nullptr;
    auto save=[&](std::string label,int width,int height,void* bytes,int stride){
        auto path=label+"-"+std::to_string(width)+"x"+std::to_string(height)+".bgra";
        auto out=fopen(path.c_str(),"wb");assert(out);
        for(int y=0;y<height;y++)fwrite((BYTE*)bytes+y*stride,4,width,out);
        fclose(out);
    };
    constexpr int sizes[][2]={{1280,720},{960,720},{1680,720},{720,1280},{720,720},{1152,720},{1440,720},{2560,720}};
    for(auto& size:sizes){
        int width=size[0],height=size[1];
        if(auto only=std::getenv("ONLY_WIDTH");only&&std::atoi(only)!=width)continue;
        SetWindowPos(w,nullptr,0,0,width,height,SWP_NOACTIVATE|SWP_NOZORDER);
        // Render the native illustration, typography and owner-drawn actions
        // at a fixed time, independent of the test monitor's work area.
        menu.view=Menu::layout(width,height,96,true);
        if(bounds){
            for(int i=0;i<Menu::Count;++i){
                auto r=menu.view.box[i];
                printf("%d,%d,-1,%d,%ld,%ld,%d,%d\n",width,height,i,
                       r.left,r.top,Menu::wide(r),Menu::high(r));
            }
            continue;
        }
        HDC target=CreateCompatibleDC(nullptr);
        BITMAPINFO info{};auto& bi=info.bmiHeader;
        bi.biSize=sizeof bi;bi.biWidth=width;bi.biHeight=-height;bi.biPlanes=1;bi.biBitCount=32;
        DWORD* pixels=nullptr;
        auto bm=CreateDIBSection(target,&info,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);
        assert(bm&&pixels);auto old=SelectObject(target,bm);
        auto panel=menu.view.pane;
        menu.panel.size(Menu::wide(panel),Menu::high(panel));
        menu.panel.render([&](Graphics& g){menu.heading(g);});
        menu.panel.blit(target,panel.left,panel.top);
        menu.artwork(target,menu.view.art,0);
        menu.nav=true;
        for(int i=0;i<Menu::Count;i++){
            DRAWITEMSTRUCT item{};item.hDC=target;item.CtlID=Menu::FirstButton+i;
            item.rcItem=menu.view.box[i];item.hwndItem=w;
            menu.drawButton(item);
        }
        GdiFlush();
        for(int i=0;i<width*height;i++)pixels[i]|=0xff000000u;
        save("home",width,height,pixels,width*4);
        SelectObject(target,old);DeleteObject(bm);DeleteDC(target);
#ifdef TERMINA_BOOT
        if(bounds)continue;
        if(std::getenv("EXTRA_ONLY")&&width!=1440&&width!=1152)continue;
        Atlas atlas;
        int a[Atlas::Count]={1,17,0,63,4,0,2,635,80,60,48,25,0,0,0,0};
        for(int expanded:{0,1})for(int mode=0;mode<4;mode++){
            menu.prefs.v[k_expand]=expanded;
            a[Atlas::Mode]=mode;a[Atlas::Hud]=mode?0:9;
            assert(atlas.update(w,a,menu.prefs.v,nullptr,0,true)==-1);
            // The layered window uses premultiplied alpha in a centered game viewport.
            std::vector<BYTE> canvas(width*height*4);
            for(int y=0;y<atlas.h;++y)for(int x=0;x<atlas.w;++x){
                auto* from=atlas.memory+4*(y*atlas.w+x);
                auto* to=canvas.data()+4*((y+(height-atlas.h)/2)*width+x+(width-atlas.w)/2);
                if((to[3]=from[3]))for(int c=0;c<3;++c)
                    to[c]=std::min(255,(255*from[c]+from[3]/2)/from[3]);
            }
            save(std::string(expanded?"expanded":"atlas")+std::to_string(mode),width,height,canvas.data(),width*4);
        }
        menu.prefs.v[k_expand]=rows[k_expand].base;
#endif
    }
    DestroyWindow(w);
}
