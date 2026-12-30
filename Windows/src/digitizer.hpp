// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "slot_data.hpp"
namespace desktop {
// Only register the overlay on touch hardware. The ordinary pointer path
// remains unconfined. The first real finger wakes the overlay, keyboard or
// controller input retires it. Contact ids own their button until release.
struct Digitizer {
    using Draw=void(*)(HWND,const TouchMap*,const int*,const SlotData*,unsigned,float,float,float,float);
    Draw draw{};
    SlotData slots;
    ULONGLONG pulseUntil=0;
    Layout layout;
    bool showing=false,tapping=false;
    POINT point{};
    Gesture gesture;
    int width{},height{};
    struct Contact {DWORD id{};int target=-1;float x{},y{},ox{},oy{};bool up{};};
    Contact contacts[32];
    bool active()const{
        for(auto& c:contacts)if(c.target>=0)return true;
        return false;
    }
    void hide(HWND w){
        if(showing&&draw)draw(w,nullptr,nullptr,nullptr,0,0,0,0,0);
        for(auto& c:contacts)c={};
        showing=tapping=false;gesture={};
    }
    void enable(HWND w,const Options& o){
        hide(w);layout.profile=-1;
        draw=(Draw)GetProcAddress(GetModuleHandleW(nullptr),"displayControls");
        if(!draw||!w)return;
        if(o[k_touch]&&(GetSystemMetrics(SM_DIGITIZER)&NID_READY))RegisterTouchWindow(w,TWF_WANTPALM);
        else if(IsTouchWindow(w,nullptr))UnregisterTouchWindow(w);
    }
    void contact(TouchMap& map,const Options& o,DWORD id,float px,float py,DWORD flags,bool onMap){
        for(auto& c:contacts)if(c.target>=0&&c.id==id){
            c.x=px;c.y=py;c.up=(flags&TOUCHEVENTF_UP)!=0;return;
        }
        if(!(flags&TOUCHEVENTF_DOWN))return;
        for(auto& c:contacts)if(c.target<0){
            int target=map.hit(px,py,o[k_pad]);
            if(target==TouchMap::STICK&&o[k_floating])target=TouchMap::SCREEN;
            if(target==TouchMap::SCREEN&&!onMap&&o[k_floating]&&px<width*.5f)target=TouchMap::STICK;
            if(o[k_haptic]&&target<TouchMap::STICK)pulseUntil=GetTickCount64()+45;
            c={id,target,px,py,px,py,false};showing=true;break;
        }
    }
    void receive(HWND w,WPARAM count,LPARAM data,const Options& o,bool onMap){
        TOUCHINPUT events[32]{};
        auto handle=(HTOUCHINPUT)data;
        unsigned n=LOWORD(count);
        bool ok=n<=32&&GetTouchInputInfo(handle,n,events,sizeof(TOUCHINPUT));
        CloseTouchInputHandle(handle);
        if(!o[k_touch]||!draw||!ok){hide(w);return;}
        RECT r{};GetClientRect(w,&r);
        width=r.right;height=r.bottom;
        if(width<=0||height<=0)return;
        layout.load(width,height);
        auto map=layout.make(width,height,layout.scale,layout.gap);
        for(unsigned i=0;i<n;++i){
            auto& e=events[i];
            if(e.dwFlags&TOUCHEVENTF_PALM)continue;
            POINT p{e.x/100,e.y/100};ScreenToClient(w,&p);
            contact(map,o,e.dwID,p.x,p.y,e.dwFlags,onMap);
        }
    }
    void sample(HWND w,const Options& o,unsigned& keys,float& x,float& y,float& rx,float& ry){
        tapping=false;
        if(!showing||!draw)return;
        if(!active()&&(keys||std::hypot(x,y)>.25f||std::hypot(rx,ry)>.25f)){hide(w);return;}
        RECT r{};GetClientRect(w,&r);
        if(r.right!=width||r.bottom!=height){hide(w);return;}
        auto map=layout.make(width,height,layout.scale,layout.gap);
        static constexpr unsigned bits[]={1,2,1024,2048,512,256,4096,8192,8,4};
        unsigned mask=0;
        float sx=0,sy=0,dist=0;int touches=0;
        for(auto& c:contacts){
            int i=c.target;if(i<0)continue;
            if(i==TouchMap::SCREEN){
                if(!touches)point={LONG(c.x),LONG(c.y)};
                else if(touches==1){
                    dist=std::hypot(point.x-c.x,point.y-c.y);
                    point={LONG((point.x+c.x)*.5f),LONG((point.y+c.y)*.5f)};
                }
                ++touches;tapping=true;
            }
            if(i<TouchMap::SCREEN)mask|=1<<i;
            if(i<TouchMap::STICK)keys|=bits[i];
            if(i==TouchMap::PAD){
                float h=c.x-map.x[i],v=c.y-map.y[i];
                float slop=map.size[i]*.13f;
                if(std::abs(h)>slop)keys|=h>0?16:32;
                if(std::abs(v)>slop)keys|=v>0?128:64;
            }
            if(i==TouchMap::STICK){
                sx=o[k_floating]?c.ox:map.x[i];sy=o[k_floating]?c.oy:map.y[i];
                float h=c.x-sx,v=c.y-sy,r=std::max(map.size[i]*.36f,std::hypot(h,v));
                x=h/r;y=v/r;
            }else if((i==TouchMap::SCREEN||i<4)&&o[k_orbit]){
                float h=c.x-c.ox,v=c.y-c.oy,r=std::hypot(h,v);
                float radius=std::min(width,height)*56.f/480;
                if(r>radius*.14f){float k=std::min(1.f,r/radius-.14f)/r;rx=h*k;ry=v*k;}
            }
            if(c.up)c={};
        }
        gesture.update(std::min(touches,2),point,dist);
        draw(w,&map,o.v,&slots,mask,sx,sy,x,y);
    }
};
}
