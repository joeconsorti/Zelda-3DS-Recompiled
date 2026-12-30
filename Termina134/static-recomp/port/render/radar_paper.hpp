// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../frame.hpp"

namespace saria::port::RadarPaper {
// A small immutable sheet. All grain, folds and deckled edges are in
// paper coordinates so the texture never crawls as the camera moves.
inline constexpr int side=128;
inline const std::shared_ptr<const Atlas>& sheet(){
    static const std::shared_ptr<const Atlas> paper=[]{
        auto pixels=std::make_shared<Atlas>(side*side);
        auto grain=[](int x,int y){
            U n=U(x)*0x9e3779b9u+U(y)*0x85ebca6bu;
            n=(n^(n>>16))*0x7feb352du;
            return float((n^(n>>15))&255)/255-.5f;
        };
        auto edge=[&](int t,int seed){
            return 3.f+1.8f*grain(t,seed)+1.2f*grain(t/3,seed)+
                   1.6f*std::sin(.13f*t+seed)+.8f*std::sin(.34f*t+seed);
        };
        auto byte=[](float x){return U(std::clamp(x,0.f,255.f));};
        for(int y=0;y<side;++y)for(int x=0;x<side;++x){
            const int u=std::min(x,127-x),v=std::min(y,127-y);
            float d=std::min({x-edge(y,1),127-x-edge(y,2),y-edge(x,3),127-y-edge(x,4),
                              float(u+v-10)+grain(x,y)*2});
            if(d<=0 || !u || !v)continue;
            const float fold=std::abs(x-64+.6f*std::sin(y*.14f));
            const float fiber=22*grain(x,y)+13*grain(x/5,y)+6*std::sin(.18f*x+.09f*y);
            const float rim=std::max(0.f,1-d/8);
            float ink=(u==9 || v==9) && u>=9 && v>=9?.54f:0.f;
            if(u>9 && v>9 && (x%18==10 || y%18==10))ink=.14f;
            // Small compass rose with a ring in the lower left.
            const float a=std::abs(x-22.f),b=std::abs(y-105.f);
            if(std::abs(std::hypot(a,b)-6)<.6f || 4*std::min(a,b)+std::max(a,b)<10)
                ink=.86f;
            const float shade=fiber-87*rim-112*ink+(fold<1?-23:fold<2?13:0);
            const float alpha=(86+rim*83+ink*55+fiber*.5f)*std::min(d,1.f);
            (*pixels)[y*side+x]=byte(217+shade)|(byte(174+shade*.93f)<<8)|
                (byte(105+shade*.65f)<<16)|(byte(alpha)<<24);
        }
        return pixels;
    }();
    return paper;
}
// A plain source-over quad. It never inherits the radar's alpha test,
// layers or depth writes. The caller inserts it before shadows and pins.
inline bool make(Frame& f,Draw& paper,U marker,float x,float y,float w,float h,float opacity){
    if(!(w>0 && h>0 && opacity>0) || f.vertices.size()+f.sharedVertices+6>1048576)return false;
    U image;
    if(!f.attach(sheet(),side,side,image))return false;
    paper={};
    paper.marker=marker;paper.first=U(f.vertices.size());paper.count=6;
    paper.sampling=linearFilter|samplerWrap(0,0);
    auto& p=paper.params;
    p.texel=image;p.width=p.height=side;p.flags=2;
    p.model[0][0]=p.model[1][1]=p.model[2][2]=1;
    p.projection[0][1]=-1.f/120;p.projection[0][3]=1;
    p.projection[1][0]=-1.f/200;p.projection[1][3]=1;
    p.projection[2][3]=-.5f;p.projection[3][3]=1;
    for(int i:{0,1,2,2,1,3}){
        Vertex v{};
        v.position[0]=x+((i&1)?w:0);v.position[1]=y+((i&2)?h:0);
        v.uv[0]=(i&1)?1.f:0.f;v.uv[1]=(i&2)?0.f:1.f;
        v.color[0]=v.color[1]=v.color[2]=1;
        v.color[3]=std::min(opacity,1.f);
        f.vertices.push_back(v);
    }
    return true;
}
}
