// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cmath>
#include <array>
namespace desktop {
#include "touch.inc"
struct Gesture {
    POINT from{},to{},origin{};
    int fingers=0;
    float distance=0,factor=1;
    bool moved=false;
    void update(int n,POINT center,float radius){
        // Rebase when a finger joins or leaves. A pinch must never become
        // a destination tap when the second finger lifts.
        from=n==fingers?to:center;
        factor=n==2&&n==fingers&&distance>1&&radius>1?radius/distance:1.f;
        if(!fingers)origin=center;
        moved=n&&(moved||n==2||std::hypot(center.x-origin.x,center.y-origin.y)>6);
        fingers=n;distance=radius;
        if(n)to=center;
    }
};
// A press on the Hyrule chart is only a selection once released. Queueing
// the initial contact before a pinch would select an unintended destination.
struct ChartPress {
    bool down=false,tracking=false,dragged=false;
    POINT anchor{};
    bool sample(bool pressed,bool inside,bool multi,POINT& p,float slop){
        if(pressed&&!down){
            tracking=inside;dragged=multi;anchor=p;
        }
        down=pressed;
        if(!tracking)return pressed;
        if(!pressed){
            p=anchor;tracking=false;
            return !dragged;
        }
        dragged|=multi||std::hypot(p.x-anchor.x,p.y-anchor.y)>=slop;
        return false;
    }
};
// Keep the same four independent postures as Options.layout. Coordinates are
// normalized within the available travel, so dragging cannot cut off buttons.
struct Layout {
    int profile=-1;
    int scale=67,gap=73;
    float x[7]{},y[7]{};
    static int identify(int w,int h){
        return 2*(std::max(w,h)<1.64*std::min(w,h))+(h>=w);
    }
    const wchar_t* name()const{
        static const wchar_t* labels[]={L"cover landscape",L"cover portrait",L"inner landscape",L"inner portrait"};
        return labels[std::max(0,profile)];
    }
    std::wstring section()const{return std::wstring(L"Touch ")+name();}
    static auto path(){return home().parent_path()/L"desktop.ini";}
    static std::wstring groupKey(int i){return L"Group"+std::to_wstring(i);}
    bool load(int w,int h){
        int index=identify(w,h);if(profile==index)return false;
        profile=index;
        auto s=section();auto ini=path();
        auto integer=[&](const wchar_t* key,int value){return int(GetPrivateProfileIntW(s.c_str(),key,value,ini.c_str()));};
        scale=std::clamp(integer(L"size",controlSize(h>=w)),50,155);
        gap=std::clamp(integer(L"gap",controlGap(h>=w)),25,150);
        for(int i=0;i<7;i++){
            wchar_t buf[64]{};
            GetPrivateProfileStringW(s.c_str(),groupKey(i).c_str(),L"",buf,64,ini.c_str());
            int a,b;
            if(swscanf(buf,L"%d,%d",&a,&b)==2&&a>=0&&b>=0&&a<=100000&&b<=100000){
                x[i]=a*.00001f;y[i]=b*.00001f;
            }else x[i]=y[i]=-1;
        }
        return true;
    }
    bool save(int size,int spacing){
        if(profile<0)return true;
        std::error_code ec;std::filesystem::create_directories(home().parent_path(),ec);
        if(ec)return false;
        auto s=section();auto ini=path();
        auto write=[&](std::wstring k,std::wstring value){
            return WritePrivateProfileStringW(s.c_str(),k.c_str(),value.empty()?nullptr:value.c_str(),ini.c_str());
        };
        if(!write(L"size",std::to_wstring(size))||!write(L"gap",std::to_wstring(spacing)))return false;
        for(int i=0;i<7;i++){
            std::wstring value;
            if(x[i]>=0)value=std::to_wstring(std::lround(x[i]*100000))+L","+std::to_wstring(std::lround(y[i]*100000));
            if(!write(groupKey(i),value))return false;
        }
        return true;
    }
    TouchMap make(int w,int h,int size,int spacing)const{
        TouchMap map(w,h,profile>=2,size,spacing);
        for(int i=0;i<7;i++)if(x[i]>=0)map.set(i,x[i],y[i]);
        return map;
    }
};
}
