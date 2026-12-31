// SPDX-License-Identifier: GPL-2.0-or-later
// Offline review harness. Use the same GDI+ code, font resources and map
// data as the desktop launcher. No game session, real saves or profiles.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cassert>
#include <vector>
#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include "menu.hpp"
#include "artwork.hpp"
using namespace desktop;
int main(){
    Gdi gdi;
    Atlas map;
    int a[Atlas::Count]{};
    a[Atlas::Mode]=1;a[Atlas::Day]=1;a[Atlas::Minute]=564;
    a[Atlas::Scene]=-1;a[Atlas::Maps]=63;a[Atlas::Owls]=1023;
    a[Atlas::Slot]=map.slot=-1;
    map.pinFile=L"unused-fixture.ini";
    for(auto& pin:map.pins)pin={-1,-1};
    _setmode(_fileno(stdin),_O_BINARY);
    int owl[20*16]{};
    const int* active=std::fread(owl,sizeof owl,1,stdin)==1?owl:nullptr;
    printf("Atlas with %s icons\n",active?"runtime":"vector fallback");
    auto shot=[&](int w,int h,int mask,int focus,const char* title,int mode=1,float zoom=1){
        a[Atlas::Cursor]=focus;a[Atlas::Restored]=mask; a[Atlas::Mode]=map.last[Atlas::Mode]=mode;
        map.focus=focus;map.filter=mode==1?0:1;
        map.zoom=zoom;map.cx=.5f;map.cy=.5f;
        if(zoom>1){auto p=map.point(focus);map.cx=p.X;map.cy=p.Y;map.bound();}
        map.w=w;map.h=h;
        float span=TerminaScreen::span(w,h,true),scale=std::min(w/span,h/240.f);
        map.viewportW=span*scale;map.viewportH=240*scale;
        map.offsetX=(w-map.viewportW)*.5f;map.offsetY=(h-map.viewportH)*.5f;
        assert(map.prepareSheet(mask));
        std::vector<unsigned> pixels(w*h);
        {
            Bitmap target(w,h,w*4,PixelFormat32bppPARGB,(BYTE*)pixels.data());
            Graphics g(&target);
            g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            g.Clear(Color(0xff000000));g.TranslateTransform(map.offsetX,map.offsetY);
            assert(map.chart(g,a,active,{-100,-100},0,false)==-1);
        }
        if(map.focus!=focus)fprintf(stderr,"Focus mismatch %s %d %d\n",title,map.focus,focus);
        assert(map.focus==focus);
        char file[150];
        snprintf(file,sizeof file,"%s-%dx%d.bgra",title,w,h);
        auto fp=fopen(file,"wb");assert(fp);
        assert(fwrite(pixels.data(),4,pixels.size(),fp)==pixels.size());fclose(fp);
    };
    for(int mask=0;mask<16;++mask){
        char title[64];snprintf(title,sizeof title,"progress-%02d",mask);
        shot(1600,900,mask,4,title);
        // Read the actual GDI+ sheet, including any cached swaps.
        Rect rect(0,0,3840,2160);
        BitmapData lock{};
        assert(map.sheet->image->LockBits(&rect,ImageLockModeRead,PixelFormat32bppARGB,&lock)==Ok);
        snprintf(title,sizeof title,"layer-%02d.bgra",mask);
        auto fp=fopen(title,"wb");assert(fp);
        for(int y=0;y<2160;++y)assert(fwrite(static_cast<BYTE*>(lock.Scan0)+lock.Stride*y,4,3840,fp)==3840);
        fclose(fp);map.sheet->image->UnlockBits(&lock);
    }
    for(int mask:{0,15})for(int i=0;i<Atlas::placesCount;i++){
        char title[64];snprintf(title,sizeof title,"area-%02d-%s",i,mask?"restored":"cursed");
        shot(1600,900,mask,i,title);
    }
    shot(1600,900,0,4,"rewind");
    for(auto size:{POINT{960,720},POINT{1200,720},POINT{1680,720},POINT{2560,720},POINT{720,1280}})
        shot(size.x,size.y,5,7,"aspect");
    shot(1600,900,7,3,"soaring",2);
    shot(1600,900,9,9,"flight",3);
    shot(1600,900,1,6,"zoom",1,2.75f);
    puts("PASS 16 masks, rewind, 40 previews, aspect ratios, zoom and flight");
}
