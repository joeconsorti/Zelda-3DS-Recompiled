// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "pause_skin.hpp"
#include "radar_paper.hpp"
#include "item_rings.hpp"
#include "oot3d/recomp_hud_metrics.h"
#include "../../offline/assets.hpp"

namespace saria::port {
// Use the live HUD batches as the placement and visibility source. This
// preserves the player's offsets, room changes and the game's alpha fades.
struct GameHud {
    bool light;
    int health;
    U radar;
    bool touch{};
    bool actions{},vanilla{};
    void itemRings(Frame& f)const{
        // The action atlas also contains the radar arrows and timers. Match
        // the eight-quad batch and replace only its plates and live verb.
        for(size_t index=0;index<f.draws.size();++index){
            const auto& d=f.draws[index];
            if(d.screen||d.mesh||(d.params.flags&1)||d.params.projection[3][2]||
               d.params.width!=256||d.count<12||d.count>54||
               d.count%6||Wide(d.first)+d.count>f.vertices.size())continue;
            if(d.params.height==128 && d.count==30){
                // The shortcut sheet begins with a 104px cross followed
                // by four directional icons. Leave the icons and fades live.
                auto v=&f.vertices[d.first];
                if(std::abs(v[0].uv[0]*256-.5f)>.01f || std::abs(v[0].uv[1]*128-127.5f)>.01f ||
                   std::abs(v[5].uv[0]*256-103.5f)>.01f || std::abs(v[5].uv[1]*128-24.5f)>.01f)continue;
                ItemRings::Batch cross;
                if(!cross.begin(f,d.marker,vanilla))continue;
                const auto b=PauseSkin::bounds(d,v,6);
                const float alpha=v->color[3];
                for(int k=0;k<6;++k)v[k].color[3]=0;
                cross.add(f,ItemRings::pad,(b.l+b.r)*.5f-(120.f*16/9-200),(b.t+b.b)*.5f,
                          (b.r-b.l)*14/13.5f,alpha);
                f.draws.insert(f.draws.begin()+index,cross.d);
                ++index;
                continue;
            }
            if(d.params.height!=256)continue;
            auto uv=[](const Vertex& v,float u,float t){
                return std::abs(v.uv[0]*256-u)<.05f && std::abs(v.uv[1]*256-t)<.05f;
            };
            const auto first=f.vertices.data()+d.first;
            const bool actionBatch=d.count==48 && uv(first[0],64,256) && uv(first[5],102,218);
            auto pair=[&](const Vertex* v){
                for(int i=0;i<12;++i){
                    float x=v[i].uv[0]*256,y=v[i].uv[1]*256;
                    if(!(std::abs(std::abs(x-83.f)-18.5f)<.05f&&
                         std::abs(std::abs(y-227.75f)-9.25f)<.05f))return false;
                }
                return true;
            };
            // Optional B can leave a padded trailing quad. Locate the
            // first mirrored tile by UV, never by the allocated draw size.
            const U start=pair(first)?0:6;
            if(!actionBatch && (start+12>d.count || !pair(first+start)))continue;
            ItemRings::Batch rings;
            const bool ready=rings.begin(f,d.marker,vanilla);
            auto replace=[&](U offset,unsigned slot){
                auto v=f.vertices.data()+d.first+offset;
                auto b=PauseSkin::bounds(d,v,6);
                const float alpha=v->color[3];
                for(int k=0;k<6;++k)v[k].color[3]=0;
                if(ready && actions && alpha>0 && b.r>b.l && b.b>b.t && b.t<240)
                    rings.add(f,slot,(b.l+b.r)*.5f-(120.f*16/9-200),(b.t+b.b)*.5f,
                              ItemRings::actionSize,alpha);
            };
            if(actionBatch){
                // The last quad is the special (mounted/minigame) B button.
                if(uv(first[42],16,247))replace(42,ItemRings::actionB);
                replace(0,ItemRings::actionA);
                // Fit the localized 64-pixel verb tile inside the bezel.
                auto v=f.vertices.data()+d.first;
                for(U k=6;k<12;++k){
                    if(!actions)v[k].color[3]=0;
                    for(int axis=0;axis<2;++axis){
                        const float center=(v[0].position[axis]+v[5].position[axis])*.5f;
                        v[k].position[axis]=center+(v[k].position[axis]-center)*.59f;
                    }
                }
            }else if(start && uv(first[0],16.5f,246.5f)){
                replace(0,ItemRings::actionB);
            }
            // Hook order is X, Y, I, II. Atlas order matches MM3D.
            constexpr unsigned labels[]{1,2,0,3};
            if(!actionBatch && ready)for(U j=start;j+12<=d.count;j+=12){
                auto v=f.vertices.data()+d.first+j;
                if(!pair(v))continue;
                auto b=PauseSkin::bounds(d,v,12);
                float w=b.r-b.l;
                if(!(w>0&&w<160))continue;
                float opacity=v->color[3];
                for(int k=0;k<12;++k)v[k].color[3]=0;
                rings.add(f,labels[(j-start)/12],(b.l+b.r)*.5f-(120.f*16/9-200),(b.t+b.b)*.5f,OOT3D::RecompHUD::Bezel*w,opacity);
            }
            if(rings.d.count){
                f.draws.insert(f.draws.begin()+index,rings.d);
                ++index;
            }
        }
    }
    void apply(Frame& f,const Assets& pack={})const{
        if(f.menu || f.title || f.vertices.size()+f.sharedVertices+4096>1048576)return;
        map(f,pack);
        if(!touch)itemRings(f);
        auto ui=[&](const Draw& d){
            return !d.screen && !d.mesh && !(d.params.flags&1) && !d.params.projection[3][2] &&
                d.count && Wide(d.first)+d.count<=f.vertices.size();
        };
        auto heart=std::find_if(f.draws.begin(),f.draws.end(),[&](const Draw& d){
            if(!ui(d) || d.params.width!=512 || d.params.height!=256 || d.count!=24*6)return false;
            // Main HUD currency and magic/hearts share a material and model.
            return std::any_of(f.draws.begin(),f.draws.end(),[&](const Draw& icon){
                return ui(icon) && icon.marker==d.marker && icon.params.texel==d.params.texel && icon.count==12;
            });
        });
        if(heart==f.draws.end())return;
        U texel;
        if(!f.attach(PauseArt::get(light).sheet,1024,512,texel))return;
        // Positions returned by bounds include the pause canvas side inset.
        constexpr float inset=120.f*16/9-200;
        PauseBrush a(f,texel,light);
        a.origin(a.Left,-inset);
        const U status=heart->marker;
        // The active cell grows from 7.8 to 10.4 about a fixed centre.
        // At most one of the first three cells is animated. Their median
        // preserves the player's HUD scale even on the last live heart.
        float heights[3];
        for(int i=0;i<3;++i){
            auto b=PauseSkin::bounds(*heart,&f.vertices[heart->first+(4+i)*6],6);
            heights[i]=b.b-b.t;
        }
        std::sort(heights,heights+3);
        const float k=heights[1]*(1.18f/3/7.8f);
        if(!(k>0))return;
        for(int i=0;i<20;i++){
            auto* v=&f.vertices[heart->first+(4+i)*6];
            auto b=PauseSkin::bounds(*heart,v,6);
            float alpha=v->color[3];
            if(alpha<=0 || b.r<=b.l || b.b<=b.t)continue;
            for(int j=0;j<6;j++)v[j].color[3]=0;
            float x=(b.l+b.r)/2,y=(b.t+b.b)/2;
            int quarters=std::clamp(health-i*16+3,0,16)/4;
            a.opacity=alpha*.54f;
            a.quad(x-16*k,y-16*k,32*k,32*k,0x150a0e,0x150a0e,832,448,64,64);
            a.opacity=alpha;
            a.quad(x-16*k,y-16*k,32*k,32*k,0x541b25,0x541b25,704,448,64,64);
            if(quarters){
                // Keep the gradient in full-heart coordinates. Damage
                // clears NE, SE, SW, NW, without cropping the white rim.
                constexpr U top=0xff7560,mid=0xec3b36,bottom=0xd8000c;
                int width=quarters==4?32:16;
                int height=quarters==1?16:32;
                a.quad(x-16*k,y-16*k,width*k,height*k,top,height==16?mid:bottom,
                       704,448,width*2,height*2);
                if(quarters==3)a.quad(x,y,16*k,16*k,mid,bottom,736,480,32,32);
                a.opacity=alpha*.733f;
                a.quad(x-7.3f*k,y-7.3f*k,4.6f*k,4.6f*k,0xffffff,0xffffff,64,448,64,64);
            }
            a.opacity=alpha;
            a.quad(x-16*k,y-16*k,32*k,32*k,0xf8f3e8,0xf8f3e8,768,448,64,64);
        }
        const size_t start=heart-f.draws.begin();
        auto flush=[&](Draw& d){
            a.draw.marker=0;
            d=a.draw;
            a.draw.first=U(f.vertices.size());a.draw.count=0;
        };
        a.draw.marker=0;
        if(a.draw.count)f.draws.insert(f.draws.begin()+start+1,a.draw);
        bool counters=false;
        for(auto& d:f.draws){
            if(!ui(d))continue;
            if(d.marker==status)counters=true;
            if(d.params.width!=256 || d.params.height!=128)continue;
            if(d.count==12 || d.count==24){
                // Gameplay also reserves two transparent cells after the
                // units and tens. Never swallow visible neighboring graphics.
                auto number=d;
                if(d.count==24){
                    const auto tail=f.vertices.data()+d.first+12;
                    if(std::any_of(tail,tail+12,[](const Vertex& v){return v.color[3]!=0;}))continue;
                    number.count=12;
                }
                PauseSkin skin;skin.light=light;
                if(skin.counter(f,number,texel,true)){
                    d=number;d.marker=0;
                }
                continue;
            }
            if(!counters || d.count!=18)continue;
            auto* v=&f.vertices[d.first];
            if(std::abs((1-v->uv[1])*128-60)>.1f)continue;
            char32_t digits[3];int n=0;
            auto b=PauseSkin::bounds(d,v,6);
            for(int j=2;j>=0;--j){
                auto* q=v+j*6;
                auto box=PauseSkin::bounds(d,q,6);
                int digit=int(std::round(q->uv[0]*256/12));
                if(digit<0 || digit>9 || q->color[3]<=0 || box.r<=box.l ||
                   std::abs(box.t-b.t)>2 || std::abs(box.r-b.r)>3*(b.r-b.l))continue;
                digits[n++]=U'0'+digit;
            }
            if(!n)continue;
            a.draw.first=U(f.vertices.size());a.draw.count=0;
            float size=(b.b-b.t)*.92f;
            a.opacity=v->color[3];
            a.text({digits,size_t(n)},b.r-size*.29f*n,(b.t+b.b)/2,size,size*.65f*n,0xfffcf0);
            flush(d);
        }
    }
    // Native maps have room-dependent transparent margins. Fit to the
    // visible crop, including reflected UVs, without editing atlas pixels.
    static PauseSkin::Bounds mapBounds(const Frame& f,const Draw& d,const Assets& pack){
        const auto* v=f.vertices.data()+d.first;
        auto b=PauseSkin::bounds(d,v,6);
        const auto& p=d.params;
        if(p.width!=128 || p.height!=128)return b;
        const unsigned char* rgba=nullptr;
        constexpr U words=128*128;
        if(p.texel&preparedTexture){
            Wide off=4ull*(p.texel&~preparedTexture);
            if(pack.data && off+4*words<=pack.bytes)rgba=pack.data+off;
        }else if(p.texel&atlasTexture){
            U slot=p.texel&~atlasTexture;
            if(slot<f.atlases.size() && f.atlases[slot] && f.atlases[slot]->size()==words)
                rgba=reinterpret_cast<const unsigned char*>(f.atlases[slot]->data());
        }else if(Wide(p.texel)+words<=f.pixels.size())
            rgba=reinterpret_cast<const unsigned char*>(f.pixels.data()+p.texel);
        if(!rgba)return b;
        float u0=0,u1=0,v0=0,v1=0;
        for(int i=0;i<6;++i){
            const auto corner=PauseSkin::bounds(d,v+i,1);
            if(corner.l==b.l)u0=v[i].uv[0];
            if(corner.r==b.r)u1=v[i].uv[0];
            if(corner.t==b.t)v0=1-v[i].uv[1];
            if(corner.b==b.b)v1=1-v[i].uv[1];
        }
        if(!(std::abs(u1-u0)>.001f && std::abs(v1-v0)>.001f))return b;
        int left=128,right=0,top=128,bottom=0;
        for(int y=0;y<128;++y)for(int x=0;x<128;++x){
            if(!rgba[(y*128+x)*4+3])continue;
            if((x==0 || x==127) && (y==0 || y==127))continue;
            left=std::min(left,x);right=std::max(right,x+1);
            top=std::min(top,y);bottom=std::max(bottom,y+1);
        }
        if(left>=right || top>=bottom)return b;
        auto project=[](float& lo,float& hi,float start,float end,int first,int last){
            float a=(first/128.f-start)/(end-start),b=(last/128.f-start)/(end-start);
            if(a>b)std::swap(a,b);
            if(a>=1 || b<=0)return;
            const float span=hi-lo;
            hi=lo+span*std::min(1.f,b);
            lo+=span*std::max(0.f,a);
        };
        project(b.l,b.r,u0,u1,left,right);project(b.t,b.b,v0,v1,top,bottom);
        return b;
    }
    void map(Frame& f,const Assets& pack)const{
        if(!radar || f.draws.size()+4>65536 || f.vertices.size()+f.sharedVertices+12>1048576)return;
        for(size_t i=0;i<f.draws.size();++i){
            auto& d=f.draws[i];
            if(d.marker!=radar || d.count!=6 || d.screen || d.mesh || (d.params.flags&1) ||
               d.params.projection[3][2] || Wide(d.first)+6>f.vertices.size())continue;
            const auto b=mapBounds(f,d,pack);
            d.sampling|=linearFilter;
            Draw shadow=d;
            shadow.uiState=9; // Shadows must never write depth over the map.
            shadow.first=U(f.vertices.size());
            float alpha=0;
            for(U j=0;j<6;++j){
                auto& v=f.vertices[d.first+j];
                v.color[3]*=.86f;
                alpha=std::max(alpha,v.color[3]);
                Vertex s=v;
                s.color[0]=s.color[1]=s.color[2]=0;s.color[3]*=.21f;
                f.vertices.push_back(s);
            }
            std::array<Draw,4> layers{{{},shadow,shadow,shadow}};
            for(int t=-1;t<=1;++t){
                layers[2+t].params.model[0][3]+=t*.55f;
                layers[2+t].params.model[1][3]+=t?1.45f:.8f;
            }
            constexpr float inset=120.f*16/9-200;
            constexpr float width=OOT3D::RecompHUD::RadarWidth,height=OOT3D::RecompHUD::RadarHeight;
            bool paper=RadarPaper::make(f,layers[0],radar,(b.l+b.r-width)*.5f-inset,
                                        (b.t+b.b-height)*.5f,width,height,alpha);
            f.draws.insert(f.draws.begin()+i,layers.begin()+(paper?0:1),layers.end());
            break;
        }
    }
};
}
