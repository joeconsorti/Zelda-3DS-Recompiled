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
    static constexpr int width=1980,height=1440,w=width/2,h=height/2;
    static constexpr int pitch=w+2,rows=h+2;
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
    float x,y; // Landmark on the 990 by 720 half-size reference.
    int u,v;   // Centre of the corresponding 3DS touch target.
    std::array<Label,3> names;
};
// Indexed by the game's 12-point navigation graph, not by the scene id.
// Keep translations and both coordinate systems next to each other.
inline constexpr std::array<Place,12> places{{
    {165,246,44,55,{U"Haunted Wasteland",U"Désert hanté",U"Desierto encantado"}},
    {209,307,72,58,{U"Gerudo's Fortress",U"Forteresse Gerudo",U"Fortaleza Gerudo"}},
    {239,394,89,78,{U"Gerudo Valley",U"Vallée Gerudo",U"Valle Gerudo"}},
    {425,607,124,173,{U"Lake Hylia",U"Lac Hylia",U"Lago Hylia"}},
    {381,390,156,87,{U"Lon Lon Ranch",U"Ranch Lon Lon",U"Rancho Lon Lon"}},
    {427,283,172,48,{U"Market",U"Place du marché",U"Ciudadela"}},
    {464,362,194,88,{U"Hyrule Field",U"Plaine d'Hyrule",U"Llanura de Hyrule"}},
    {612,130,205,32,{U"Death Mountain",U"Mont du Péril",U"Montaña de la Muerte"}},
    {607,306,221,54,{U"Kakariko Village",U"Village Cocorico",U"Villa Kakariko"}},
    {751,452,251,95,{U"Lost Woods",U"Bois perdus",U"Bosque Perdido"}},
    {636,478,276,112,{U"Kokiri Forest",U"Forêt Kokiri",U"Bosque Kokiri"}},
    {699,357,299,62,{U"Zora's Domain",U"Domaine Zora",U"Región de los zora"}}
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
    static constexpr float left=-174,top=35.5f,width=236.5f,height=172,mid=121.5f;
    static constexpr float minusX=90,plusX=155,zoomY=191;
    static constexpr float scale(float span){return std::min(1.f,(span-10)/348);}
    static constexpr float zooms[]={1.f,1.5f,2.f,3.f};
    bool has(unsigned i)const{return i<places.size() && (visible&(1u<<i));}
    Point landmark(unsigned i)const{
        const auto& p=places[i];
        return {mirror?1-p.x/990:p.x/990,p.y/720};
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
