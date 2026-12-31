// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../frame.hpp"
#include "common/atomic_shared_ptr.h"
#include <array>
#include <optional>
#include <mutex>
#include <string_view>

namespace saria::port::hyrule {
// The JPEG is decoded once at startup. The UI sampler supports 1024px
// per axis. Keep every source pixel and a neighbouring row/column on each
// side so a bilinear lookup remains continuous across tile boundaries.
struct Paper {
    static constexpr int width=1920,height=1080,w=width/2,h=height/2;
    static constexpr int pitch=w+2,rows=h+2;
    static_assert(width%2==0 && height%2==0 && pitch<=1024 && rows<=1024);
    std::array<std::shared_ptr<const Atlas>,4> tiles;
    template<class Copy> static std::shared_ptr<const Paper> decode(Copy read){
        auto out=std::make_shared<Paper>();
        for(int i=0;i<4;++i){
            auto pixels=std::make_shared<Atlas>(pitch*rows);
            const int x=i%2*w,y=i/2*h;
            for(int j=0;j<rows;++j){
                U* dst=pixels->data()+j*pitch;
                if(!read(std::clamp(y+j-1,0,height-1)*width+std::max(0,x-1),
                         dst+(x==0),w+1))return {};
                if(!x)dst[0]=dst[1];else dst[w+1]=dst[w];
            }
            out->tiles[i]=std::move(pixels);
        }
        return out;
    }
};
inline Common::AtomicSharedPtr<const Paper> artwork;

using Label=std::u32string_view;
struct Place {
    // Pin and independently framed preview on a 2048 by 1152 artist grid.
    // The touch graph stays in the original game's coordinate system.
    float x,y;
    float previewX,previewY,previewWidth;
    int u,v;   // Centre of the corresponding 3DS touch target.
    std::array<Label,3> names;
};
// Indexed by the game's 12-point navigation graph, not by the scene id.
// Keep translations and both coordinate systems next to each other.
inline constexpr std::array<Place,12> places{{
    {291,269,284,195,555,44,55,{U"Haunted Wasteland",U"Désert hanté",U"Desierto encantado"}},
    {326,481,325,467,372,72,58,{U"Gerudo's Fortress",U"Forteresse Gerudo",U"Fortaleza Gerudo"}},
    {458,626,456,609,355,89,78,{U"Gerudo Valley",U"Vallée Gerudo",U"Valle Gerudo"}},
    {738,975,723,947,580,124,173,{U"Lake Hylia",U"Lac Hylia",U"Lago Hylia"}},
    {863,568,879,558,408,156,87,{U"Lon Lon Ranch",U"Ranch Lon Lon",U"Rancho Lon Lon"}},
    {1019,294,1017,288,470,172,48,{U"Market",U"Place du marché",U"Ciudadela"}},
    {1096,555,960,588,776,194,88,{U"Hyrule Field",U"Plaine d'Hyrule",U"Llanura de Hyrule"}},
    {1282,111,1281,119,347,205,32,{U"Death Mountain",U"Mont du Péril",U"Montaña de la Muerte"}},
    {1409,317,1424,310,454,221,54,{U"Kakariko Village",U"Village Cocorico",U"Villa Kakariko"}},
    {1550,632,1632,594,397,251,95,{U"Lost Woods",U"Bois perdus",U"Bosque Perdido"}},
    {1501,819,1632,789,690,276,112,{U"Kokiri Forest",U"Forêt Kokiri",U"Bosque Kokiri"}},
    {1810,263,1718,316,636,299,62,{U"Zora's Domain",U"Domaine Zora",U"Región de los zora"}}
}};
struct Point {float x,y;};
struct Rect {float x,y,w,h;};
struct State {
    U selected{},visible{},flashing{},level{};
    bool mirror{},complete{};
    float pulse{};
    float magnification{};
    Point centre{};
    float zoom()const{return magnification?magnification:zooms[level];}
    void focus(Point c,float z){
        magnification=std::clamp(z,1.f,4.f);
        float r=.5f/magnification;
        centre={std::clamp(c.x,r,1-r),std::clamp(c.y,r,1-r)};
    }
    void move(Point from,Point to,float ratio){
        if(!std::isfinite(ratio)||ratio<=0)return;
        auto r=crop();
        float z=std::clamp(zoom()*ratio,1.f,4.f);
        // Preserve the source point beneath the two-finger centroid.
        focus({r.x+(from.x-left)*r.w/width-(to.x-left-width/2)/(width*z),
               r.y+(from.y-top)*r.h/height-(to.y-top-height/2)/(height*z)},z);
    }
    static constexpr U bigger=1u<<10,smaller=1u<<11;
    static constexpr float gridW=2048,gridH=1152;
    static constexpr float left=-208,top=36,width=304,height=171,mid=top+height/2;
    static_assert(width*Paper::height==height*Paper::width);
    static constexpr float panelOffset=34;
    static constexpr float minusX=90+panelOffset,plusX=155+panelOffset,zoomY=191;
    static constexpr Rect previewBox{79+panelOffset,67,87,50};
    static constexpr float scale(float span){return std::min(1.f,(span-10)/(-2*left));}
    static constexpr float zooms[]={1.f,1.5f,2.f,3.f};
    bool has(unsigned i)const{return i<places.size() && (visible&(1u<<i));}
    Point landmark(unsigned i)const{
        const auto& p=places[i];
        return {mirror?1-p.x/gridW:p.x/gridW,p.y/gridH};
    }
    Rect preview()const{
        const auto& p=places[selected];
        const float w=p.previewWidth/gridW;
        const float h=w*gridW/gridH*previewBox.h/previewBox.w;
        const float x=std::clamp(p.previewX/gridW-w/2,0.f,1-w);
        const float y=std::clamp(p.previewY/gridH-h/2,0.f,1-h);
        return {mirror?1-x-w:x,y,w,h};
    }
    Rect crop()const{
        auto c=magnification?centre:landmark(selected);
        const float side=1/zoom();
        return {std::clamp(c.x-side/2,0.f,1-side),std::clamp(c.y-side/2,0.f,1-side),side,side};
    }
    Point pin(unsigned i)const{
        auto p=landmark(i);auto r=crop();
        return {left+(p.x-r.x)*width/r.w,top+(p.y-r.y)*height/r.h};
    }
    static bool inside(Point p,float margin){
        return p.x>=left+margin && p.x<=left+width-margin &&
               p.y>=top+margin && p.y<=top+height-margin;
    }
    // Input from Android is centred on the 16:9 canvas, in 240-high units.
    static Point logical(float x,float y,float span){
        const float k=scale(span);
        return {(x-120.f*16/9)/k,mid+(y-mid)/k};
    }
    static unsigned zoomKey(Point p){
        if(std::abs(p.y-zoomY)>11)return 0;
        if(std::abs(p.x-minusX)<15)return smaller;
        if(std::abs(p.x-plusX)<15)return bigger;
        return 0;
    }
    std::optional<std::array<float,2>> contact(Point p)const{
        if(!inside(p,-1))return {};
        float best=12*12;
        const Place* target=nullptr;
        for(unsigned i=0;i<places.size();++i)if(has(i)){
            const auto pos=pin(i);
            if(!inside(pos,6))continue;
            const float dx=p.x-pos.x,dy=p.y-pos.y,d=dx*dx+dy*dy;
            if(d<best){best=d;target=&places[i];}
        }
        if(!target)return {};
        return std::array{(mirror?320-target->u:target->u)/320.f,target->v/240.f};
    }
};
// Touch updates the next view. Hit tests always use the last rendered
// view, even when multiple touch events arrive between game frames.
struct ChartView {
    std::mutex lock;
    State current{},next{};
    bool active=false;
    void frame(State& map){
        std::lock_guard guard(lock);
        if(!active || map.mirror!=current.mirror)map.focus(map.landmark(map.selected),1);
        else map.focus(map.selected==current.selected?next.centre:map.landmark(map.selected),next.zoom());
        next=map;
    }
    void publish(const State& map){
        std::lock_guard guard(lock);
        current=map;active=true;
    }
    // Sample gesture input at panel cadence, between simulation frames.
    // Hit testing tracks the same crop shown by the display thread.
    bool sample(State& state){
        std::lock_guard guard(lock);
        if(!active)return false;
        current=next;
        state=current;
        return true;
    }
    void reset(){
        std::lock_guard guard(lock);
        active=false;
    }
    auto contact(Point p){
        std::lock_guard guard(lock);
        return active?current.contact(p):std::nullopt;
    }
    void gesture(Point a,Point b,float ratio){
        std::lock_guard guard(lock);
        if(active)next.move(a,b,ratio);
    }
    void step(bool increase){
        std::lock_guard guard(lock);
        if(!active)return;
        float z=next.zoom();
        constexpr float levels[]={1,1.5f,2,3,4};
        if(increase){
            for(float f:levels)if(f>z+.001f){z=f;break;}
        }else for(int i=4;i>=0;--i)if(levels[i]<z-.001f){z=levels[i];break;}
        next.focus(next.landmark(next.selected),z);
    }
};
inline ChartView view;
inline std::atomic<bool> displayed{};
} // namespace saria::port::hyrule
