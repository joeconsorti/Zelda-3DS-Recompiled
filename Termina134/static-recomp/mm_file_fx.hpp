// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/frame.hpp"
#include "mm3d/file_particles.h"

namespace saria::port {
// The desktop renderer consumes a UV tag on the backdrop. Here the game
// submits an ordinary tiled backdrop. Batch both layers behind its cards.
struct FileFx {
    using Vec=std::array<float,4>;
    struct Style { Vec meter,softness; std::array<Vec,3> colors; };
    std::array<MM3D::FileParticles::Animation,2> animation{};
    U pending{};
    std::array<Vec,3> badges{};
    static constexpr unsigned tile=64;
    static auto sprite(){
        std::array<U,tile*tile> pixels{};
        for(unsigned i=0;i<pixels.size();++i){
            const float x=(float(i%tile)+.5f)/tile*2-1,y=(float(i/tile)+.5f)/tile*2-1;
            const float r=x*x+y*y;
            const float rays=std::exp(-90*std::abs(x*y)-6*r);
            const float a=std::min(1.f,1.2f*std::exp(-40*r)+.45f*rays+.25f*std::exp(-5*r));
            pixels[i]=0xffffffu|(U(a*255+.5f)<<24);
        }
        return pixels;
    }
    void append(Frame& f,U tick){
        using namespace MM3D::FileParticles;
        if(f.dekPage!=Frame::Files && f.dekPage!=Frame::Details)return;
        auto it=std::find_if(f.draws.begin(),f.draws.end(),[&](const Draw& d){
            if(d.screen || d.params.flags!=2 || d.params.width!=512 || d.params.height!=256 ||
               d.count<12 || size_t(d.first)+d.count>f.vertices.size())return false;
            float low=240,high=0;
            for(U i=0;i<6;++i){
                const float y=f.vertices[d.first+i].position[1];
                low=std::min(low,y);high=std::max(high,y);
            }
            return low<=1 && high>=239;
        });
        if(it==f.draws.end() || f.draws.size()>=65536 ||
           f.pixels.size()+tile*tile>4194304 ||
           f.vertices.size()+f.sharedVertices+MaxParticles*12>1048576)return;
        const auto settings=Get();
        const auto backdrop=f.vertices[it->first];
        Draw d{};
        d.marker=Frame::fileParticles;d.params=it->params;d.first=U(f.vertices.size());d.sampling=linearFilter|samplerWrap(0,0);
        d.params.width=d.params.height=tile;d.params.texel=U(f.pixels.size());
        for(unsigned layer=0;layer<settings.size();++layer){
            const auto& s=settings[layer];
            auto& anim=animation[layer];
            anim.Update(s,std::int64_t(tick)*1000000/30);
            Style style{};
            std::array<Vec,MaxParticles> regions{};
            anim.Prepare(regions,style,s,432.f,layer*MaxParticles);
            for(unsigned i=0;i<unsigned(style.meter[0]);++i){
                auto [x,y,size,alpha]=regions[i];
                // Keep a stable quad per slot across fade-in and fade-out.
                if(alpha<.003f)alpha=0;
                const float angle=style.softness[2]+float(i)*2.4f;
                const float radius=size*(2.4f+style.meter[2]*style.softness[0]);
                const float c=std::cos(angle)*radius,t=std::sin(angle)*radius;
                Vertex v{};
                const auto& color=style.colors[s.variations?i%3:0];
                for(unsigned k=0;k<3;++k)v.color[k]=std::min(1.f,color[k]*(1+style.meter[3]));
                v.color[3]=alpha*backdrop.color[3];
                v.position[2]=backdrop.position[2];
                for(unsigned j:{0,1,2,2,1,3}){
                    const float u=2*(v.uv[0]=float(j&1))-1,w=2*(v.uv[1]=float(j>>1))-1;
                    v.position[0]=x-16+c*u-t*w;v.position[1]=y+c*w+t*u;
                    f.vertices.push_back(v);
                }
            }
        }
        d.count=U(f.vertices.size())-d.first;
        if(!d.count)return;
        static const auto image=sprite();
        f.pixels.insert(f.pixels.end(),image.begin(),image.end());
        f.draws.insert(it+1,d);
        // Owl suspensions share the particle texture but sit above the
        // native plate. Card motion and opacity come from the DekUI hook.
        if(f.dekPage!=Frame::Files || !pending || f.draws.size()>=65536 ||
           f.vertices.size()+f.sharedVertices+18>1048576)return;
        d.marker=Frame::fileBadges;d.first=U(f.vertices.size());
        const float pulse=.5f+.5f*std::cos(float(tick%60)*.104719755f);
        for(unsigned i=0;i<3;++i){
            auto [x,y,scale,opacity]=badges[i];
            if(!(pending&(1u<<i)) || !(scale>0 && scale<=4 && opacity>0 &&
                std::isfinite(x) && std::isfinite(y)))continue;
            const float radius=(14.f+4*pulse)*scale;
            Vertex v{};
            v.color[0]=.16f;v.color[1]=.96f;v.color[2]=1.f;
            v.color[3]=std::min(1.f,opacity)*(.8f+.2f*pulse);
            v.position[2]=backdrop.position[2];
            for(unsigned j:{0,1,2,2,1,3}){
                v.position[0]=x+radius*(2*(v.uv[0]=float(j&1))-1);
                v.position[1]=y+radius*(2*(v.uv[1]=float(j>>1))-1);
                f.vertices.push_back(v);
            }
        }
        d.count=U(f.vertices.size())-d.first;
        if(d.count)f.draws.push_back(d);
    }
};
}
