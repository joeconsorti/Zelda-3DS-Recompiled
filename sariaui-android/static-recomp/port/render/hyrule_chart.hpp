// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "hyrule.hpp"
#include "pause_art.hpp"
#include <bit>

namespace saria::port::hyrule {
// All geometry is submitted to the game's own UI pass. The drawing and
// touch transforms share State::scale, crop and the landmark table.
struct Chart {
    const State& state;
    unsigned language;
    bool light;

    // Retire only the native world layers between backdrop and prompts.
    // Two dynamic 1024x512 parchment sheets otherwise consume a quarter
    // of the upload budget. Do not shift other texture handles in flight.
    static bool prepare(Frame& f,const Paper& paper,std::array<U,4>& handles){
        size_t start=f.draws.size(),end=0;
        for(size_t n=0;n<f.draws.size();++n){
            auto& d=f.draws[n];
            if(d.mesh || d.screen || !d.marker || (d.params.flags&1))continue;
            if(d.marker==f.pause.background)start=std::min(start,n);
            if(d.marker==f.pause.header || d.marker==f.pause.icons || d.marker==f.pause.text ||
               d.marker==f.pause.corner)end=n+1;
        }
        if(start>=end || f.atlases.size()>4092)return false;
        auto remove=[&](size_t i){
            const auto& d=f.draws[i];
            return i>=start && i<end && !d.screen && !d.mesh && !(d.params.flags&1)
                    && !d.params.projection[3][2];
        };
        std::array<U,2> discard{};
        unsigned count=0;
        size_t words=f.atlasWords+f.pixels.size()+4*Paper::pitch*Paper::rows;
        for(size_t i=start;i<end && count<discard.size();++i){
            const auto& p=f.draws[i].params;
            if(!remove(i) || !(p.texel&atlasTexture) || p.width!=1024 || p.height!=512 ||
               (p.texel&~atlasTexture)>=f.atlases.size())continue;
            U index=p.texel&~atlasTexture;
            if(count && discard[0]==index)continue;
            bool shared=false;
            for(size_t n=0;n<f.draws.size();++n)
                if(!remove(n) && f.draws[n].params.texel==p.texel){shared=true;break;}
            if(shared)continue;
            discard[count++]=index;
            words-=f.atlases[index]->size();
        }
        if(words>4194304)return false;
        for(size_t i=start;i<end;++i)if(remove(i))f.draws[i]={};
        for(unsigned i=0;i<4;++i){
            if(i<count){
                U idx=discard[i];
                f.atlasWords-=f.atlases[idx]->size();
                f.atlases[idx]=paper.tiles[i];
                f.atlasWords+=paper.tiles[i]->size();
                handles[i]=atlasTexture|idx;
            }else{
                handles[i]=atlasTexture|U(f.atlases.size());
                f.atlases.push_back(paper.tiles[i]);
                f.atlasWords+=paper.tiles[i]->size();
            }
        }
        return true;
    }
    // Source rectangles are in artist coordinates, destinations in 240p
    // units. Clip to a tile in source space, then project the shared edge.
    void image(PauseBrush& a,unsigned i,Rect src,Rect dst)const{
        const float tx=float(i%2)*.5f,ty=float(i/2)*.5f;
        if(state.mirror)src.x=1-src.x-src.w;
        float l=std::max(tx,src.x),r=std::min(tx+.5f,src.x+src.w);
        float t=std::max(ty,src.y),b=std::min(ty+.5f,src.y+src.h);
        if(r<=l || b<=t)return;
        float x=state.mirror?src.x+src.w-r:l-src.x;
        float u=1+((state.mirror?r:l)-tx)*Paper::width;
        float v=1+(t-ty)*Paper::height;
        float du=(r-l)*Paper::width*(state.mirror?-1:1),dv=(b-t)*Paper::height;
        constexpr float sx=float(PauseArt::width)/Paper::pitch,sy=float(PauseArt::height)/Paper::rows;
        a.quad(dst.x+dst.w*x/src.w,dst.y+dst.h*(t-src.y)/src.h,
               dst.w*(r-l)/src.w,dst.h*(b-t)/src.h,
               0xffffff,0xffffff,u*sx,v*sy,du*sx,dv*sy);
    }
    static void softenCorners(PauseBrush& a,Rect rect,float r,U edge){
        for(int right:{0,1})for(int lower:{0,1})
            a.quad(rect.x+right*(rect.w-r),rect.y+lower*(rect.h-r),r,r,edge,edge,
                   right?702.5f:640.5f,lower?510.5f:448.5f,right?-62:62,lower?-62:62);
    }
    void surround(PauseBrush& a)const{
        a.origin(a.Across);
        a.quad(0,0,1,240,0x193d32,0x081615);
        a.origin(a.Chart);
        for(int sign:{-1,1}){
            const float x=sign*174.f;
            a.opacity=.18f;
            for(float r:{49.f,68.f,90.f}){
                for(int k=0;k<36;++k){
                    const float theta=(k-9)*.08726646f;
                    float u=std::cos(theta),v=std::sin(theta);
                    a.line(x+sign*r*u,State::mid+r*v,x+sign*r*std::cos(theta+.08726646f),
                           State::mid+r*std::sin(theta+.08726646f),.43f,a.bronze);
                    if(!(k%3))a.diamond(x+sign*r*u,State::mid+r*v,k%9?.8f:1.7f);
                }
            }
            a.opacity=.56f;
            a.line(x,State::mid,x+sign*78,State::mid,.52f,a.bronze);
            a.diamond(x+sign*15,State::mid,3);
            a.diamond(x+sign*15,State::mid,1.3f,a.ink);
        }
        a.opacity=1;
        a.frame(State::left-2,State::top-2,State::width+4,State::height+4,
                a.gold,0x51351c,0x51351c,6.2f,.75f);
        a.frame(71,37.5f,103,168,0xc19b60,0x25463a,0x0d2520,7.4f,.65f);
        a.frame(77.5f,65.5f,90,53,0xcaa367,0x10251e,0x10251e,5.5f);
    }
    void pins(PauseBrush& a)const{
        for(unsigned i=0;i<places.size();++i){
            auto p=state.pin(i);
            if(i==state.selected || !state.has(i) || !State::inside(p,6))continue;
            const bool guide=(state.flashing>>i)&1;
            a.glow(p.x,p.y+.6f,7,0x271605,.72f);
            a.disc(p.x,p.y,4.35f,0x321d0e);
            a.disc(p.x,p.y,3.85f,0xffe5a5);
            a.disc(p.x,p.y,3.1f,0x0b2830);
            if(guide){
                a.diamond(p.x,p.y,2.6f,0x78ffd6);
                a.glow(p.x,p.y,5.5f,0x68ffcc,.24f+state.pulse*.34f);
            }else a.disc(p.x,p.y,2,0x97c4ff);
            a.disc(p.x-.55f,p.y-.7f,.6f,0xffffff);
        }
        auto [x,y]=state.pin(state.selected);
        if(!State::inside({x,y},12))return;
        a.glow(x,y,15.f,0x381900,.5f);
        a.ring(x,y,9.2f,1.5f,0x361f0e);
        a.ring(x,y,8.6f,.8f,0xffed98);
        a.disc(x,y,5.9f,0x23170b);
        a.disc(x,y,5.3f,0xffdf82);
        a.disc(x,y,4.3f,0x922f21);
        a.diamond(x,y,3.5f,0xfff1ae);
        for(float s:{-1.f,1.f}){
            float d=s*(9.1f+state.pulse*1.1f);
            for(auto q:{Point{x+d,y},Point{x,y+d}}){
                a.diamond(q.x,q.y,2.8f,0x39230d);
                a.diamond(q.x,q.y,2,0xffe285);
            }
        }
    }
    void inspector(PauseBrush& a)const{
        constexpr Label legends[][3]={{U"Locations",U"Lieux",U"Lugares"},
            {U"Zoom",U"Zoom",U"Zoom"},{U"Gold Skulltulas",U"Skulltulas d'or",U"Skulltulas doradas"}};

        const auto& s=state;
        constexpr float cx=122.5f;
        a.flourish(cx,37.5f,23);
        a.text(places[s.selected].names[language],cx,52,11.8f,93);
        for(float x:{79.f,166.f})for(float y:{67.f,117.f}){
            a.disc(x,y,1.9f,0x483018);a.disc(x,y,1.2f,a.gold);
        }
        a.line(81,128,164,128,.5f,a.bronze);
        a.diamond(cx,128,2.2f);a.diamond(cx,128,.85f,a.ink);
        const unsigned n=std::popcount(s.visible);
        const char32_t num[]={U'1',char32_t('0'+n%10),U' ',U'/',U' ',U'1',U'2'};
        a.text(legends[0][language],104,140,9,43);
        a.text(Label(num+(n<10),7-(n<10)),147,140,9.7f,36,a.gold);
        if(s.complete){
            a.diamond(83,154,2.7f,a.gold);
            a.text(legends[2][language],127,154,8.4f,78,a.gold);
        }else{
            for(int j=0;j<12;++j){
                a.disc(84+7*j,153,2.2f,0x081714);
                a.disc(84+7*j,153,1.65f,j<int(n)?0xeec578:0x435448);
            }
        }
        a.text(legends[1][language],cx,170,8.8f,47,0xd1c69f);
        const int tenths=int(s.zoom()*10+.5f);
        const char32_t label[]={char32_t(U'0'+tenths/10),U'.',char32_t(U'0'+tenths%10),U'x',0};
        a.text(label,cx,191,10,27);
        for(bool plus:{false,true}){
            const float x=plus?State::plusX:State::minusX,y=State::zoomY;
            const bool enabled=plus?s.zoom()<4:s.zoom()>1;
            a.opacity=enabled?1.f:.45f;
            a.frame(x-13,y-9,26,18,0xd3ae6e,0x395a42,0x192e20,6);
            a.text(plus?U"X":U"Y",x-5,y,8.4f,9);
            a.line(x+1,y,x+8,y,1.1f);
            if(plus)a.line(x+4.5f,y-3.5f,x+4.5f,y+3.5f,1.1f);
        }
        a.opacity=1;
    }
    template<class Bars>
    bool compose(Frame& f,U texel,const Paper& paper,Bars bars)const{
        if(state.selected>=places.size() || state.level>=4 || language>=3)return false;
        std::array<U,4> handles{};
        if(!prepare(f,paper,handles))return false;
        PauseBrush background(f,texel,light);
        surround(background);
        f.draws.push_back(background.draw);
        bars();
        f.mapLayer={f.draws.size(),f.vertices.size(),handles,texel,language,light};
        contents(f);
        return true;
    }
    void contents(Frame& f)const{
        const auto& handles=f.mapLayer.tiles;
        const U texel=f.mapLayer.texel;
        const auto point=state.landmark(state.selected);
        constexpr float sw=.197f,sh=sw*1.375f*50/87;
        Rect detail{std::clamp(point.x-sw*.5f,0.f,1-sw),std::clamp(point.y-sh*.5f,0.f,1-sh),sw,sh};
        for(unsigned i=0;i<4;++i){
            PauseBrush tile(f,handles[i],light);
            tile.origin(tile.Chart);
            tile.draw.params.width=Paper::pitch;tile.draw.params.height=Paper::rows;
            image(tile,i,state.crop(),{State::left,State::top,State::width,State::height});
            image(tile,i,detail,{79,67,87,50});
            if(tile.draw.count)f.draws.push_back(tile.draw);
        }
        PauseBrush a(f,texel,light);
        a.origin(a.Chart);
        softenCorners(a,{State::left,State::top,State::width,State::height},4.2f,0x51351c);
        softenCorners(a,{79,67,87,50},4,0x10251e);
        pins(a);
        inspector(a);
        f.draws.push_back(a.draw);
    }
    static void refresh(Frame& f,int64_t stamp){
        State state;
        if(!view.sample(state))return;
        const auto& layer=f.mapLayer;
        // Choreographer timestamps are nanoseconds. Preserve the one-second
        // cursor cycle at 60, 90, 120 Hz and variable display rates.
        state.pulse=.5f-.5f*std::cos(float(stamp%1000000000)*6.283185307e-9f);
        f.draws.resize(layer.draw);
        f.vertices.resize(layer.vertex);
        Chart{state,layer.language,layer.light}.contents(f);
    }
};
} // namespace saria::port::hyrule
