// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/frame.hpp"
#include "port/render/screen_edges.hpp"
#include "mm_inventory_skin.hpp"

namespace saria::port {
// The viewport is in presentation pixels. World resolution, FOV and the
// extent of the internal 3D attachment never participate in menu layout.
struct ScreenEffects : ScreenEdges {
    // The startup revision and its fairy are one sprite. The first fade
    // submits it before the Press Start prompt is active. Match the native
    // placement, independent of the runtime address of the startup node.
    static bool revision(const Draw& d){
        const auto& p=d.params;
        return !d.screen && d.count==4 && !(p.flags&1) && !p.projection[3][2] &&
               p.width==64 && p.height==16 && p.model[0][0]==64 && p.model[1][1]==16 &&
               p.model[0][3]==367 && p.model[1][3]==231;
    }
};

// DekUI submits a 400 x 24 location gradient, followed by one or more
// batches of glyphs and shadows. Keep their original horizontal spacing
// and move the group by the unused half-width of the game viewport.
struct LocationBanner {
    bool active=false;
    float top=0;
    bool belongs(const Frame& f,const Draw& d){
        const auto& p=d.params;
        if(d.marker!=Frame::menuBatch || d.screen || d.mesh || p.flags!=2 ||
           !d.count || d.count%6 || Wide(d.first)+d.count>f.vertices.size())return false;
        const Vertex* v=f.vertices.data()+d.first;
        if(!p.width && !p.height && d.count==6){
            float l=v[0].position[0],r=l,b=v[0].position[1];
            top=b;
            for(int i=1;i<6;++i){
                l=std::min(l,v[i].position[0]);r=std::max(r,v[i].position[0]);
                top=std::min(top,v[i].position[1]);b=std::max(b,v[i].position[1]);
            }
            return l==0 && r==400 && b-top==24;
        }
        // HD text changes the atlas resolution, not the glyph coordinates.
        if(!active || p.width!=p.height || p.width<256 || p.width%256)return false;
        for(U i=0;i<d.count;++i)
            if(v[i].position[1]<top-1 || v[i].position[1]>top+25)return false;
        return true;
    }
    void anchor(Draw::Constants& p,const Frame& f,const Draw& d,float sx){
        active=belongs(f,d);
        if(!active || sx<=0)return;
        // Widen the untextured strip alone. Lettering stays at the authored
        // size and follows the left edge of the game viewport.
        if(!d.params.width){
            for(float& v:p.projection[1])v/=sx;
        }else for(int i=0;i<4;++i)
            p.projection[1][i]+=(1-sx)*p.projection[3][i];
    }
};

// File selection is composed on the original 432-unit DekUI canvas.
// Keep the sliding cards and their hit boxes together, clip parked panels,
// and let only the backdrop, motes and bottom prompts leave the canvas.
struct FileLayout {
    enum Layer { Card, Base, Paper, Motes, Legend };
    float span,fit;
    explicit FileLayout(float width):span(width),fit(std::min(width/432.f,1.f)){}
    static bool active(const Frame& f){
        return f.dekPage==Frame::Files || f.dekPage==Frame::Details || f.dekPage==Frame::FilePrompt;
    }
    static Layer layer(const Frame& f,const Draw& d){
        if(d.marker==Frame::fileParticles)return Motes;
        if(d.marker!=Frame::menuBatch || d.mesh || (d.params.flags&1) || !d.count ||
           d.count%6 || Wide(d.first)+d.count>f.vertices.size())return Card;
        float l=1e6f,r=-l,t=l,b=r;
        for(U i=d.first;i<d.first+6;i++){
            auto v=f.vertices[i].position;
            l=std::min(l,v[0]);r=std::max(r,v[0]);t=std::min(t,v[1]);b=std::max(b,v[1]);
        }
        if(t<=1 && b>=239){
            if(!d.params.width && r-l>=400)return Base;
            if(d.count==24 && r-l>=159)return Paper;
        }
        if(f.dekPage!=Frame::FilePrompt && l>=340 && r<=404 && t>=208 && b<=236)return Legend;
        return Card;
    }
    void particles(const Frame& f,Vertex* out)const{
        for(const auto& d:f.draws){
            if(d.marker!=Frame::fileParticles || d.count%6 || Wide(d.first)+d.count>f.vertices.size())continue;
            for(U i=d.first;i<d.first+d.count;i+=6){
                float x=0;
                for(U j=i;j<i+6;j++)x+=f.vertices[j].position[0];
                const float shift=(x/6-200)*(span/432-1);
                for(U j=i;j<i+6;j++)out[j].position[0]=f.vertices[j].position[0]+shift;
            }
        }
    }
    void project(Draw::Constants& p,Layer layer)const{
        if(layer==Base)return;
        // The four wallpaper tiles cover 640 units. Zoom only when needed,
        // keeping the circular motifs and individual particles proportional.
        const float k=layer==Paper?std::max(1.f,span/640):layer==Card?fit:1;
        const float dx=layer==Legend?1-416/span:0;
        for(int i=0;i<4;i++){
            p.projection[1][i]=p.projection[1][i]*432*k/span-dx*p.projection[3][i];
            p.projection[0][i]*=k;
        }
    }
};

struct PauseLayout {
    const float width, left, right;
    const bool book,ledger,local;
    static constexpr U menuBatch=Frame::menuBatch;
    PauseLayout(const Frame& f,float span):
        width(span),left(200-width*.5f),right(200+width*.5f),
        book(InventorySkin::book(f.dekPage)),
        ledger(book && std::any_of(f.draws.begin(),f.draws.end(),
            [](const Draw& d){return d.marker==InventorySkin::marker;})),
        local(f.dekPage==Frame::Map && std::any_of(f.draws.begin(),f.draws.end(),
            [](const Draw& d){return d.marker==InventorySkin::marker;})){}
    // Split mixed batches at quad boundaries, preserving UVs, depth, colors
    // and native animation. Only modify the upload, never the replay frame.
    void upload(const Frame& f,Vertex* out)const{
        for(auto& d:f.draws){
            if((ledger || local) && d.marker==InventorySkin::marker && Wide(d.first)+d.count<=f.vertices.size()){
                InventorySkin::layout(d,f,out,width);
                continue;
            }
            if(d.marker!=menuBatch || (d.params.flags&1) || d.count%6 ||
               Wide(d.first)+d.count>f.vertices.size())continue;
            for(U j=d.first;j<d.first+d.count;j+=6){
                float l=1e6f,r=-l,t=l,b=r;
                for(U i=j;i<j+6;++i){
                    auto p=f.vertices[i].position;
                    l=std::min(l,p[0]);r=std::max(r,p[0]);t=std::min(t,p[1]);b=std::max(b,p[1]);
                }
                for(U i=j;i<j+6;++i){
                    auto p=out[i].position;
                    const auto src=f.vertices[i].position;
                    float x=src[0],y=src[1];
                    // DekUI v2 SubmenuHeader anchors. The shadow and time
                    // backdrop are batched with the 400-wide title strip.
                    if(local){
                        const float k=std::min(1.f,width/400);
                        x=200+(x-200)*k;
                        y=120+(y-120)*k;
                    }else if(ledger){
                        // The old header and Y label are replaced by the
                        // shared chrome. Preserve the live X/A/B descriptions
                        // (including disabled actions) in the bottom bar.
                        const float mid=(t+b)*.5f;
                        // The white mask strips under the rounded paper
                        // rows belong to the original scrolling surface.
                        const bool strip=!d.params.width && l<0 && r-l>215 && r-l<218;
                        if(strip || b<=32 || (b<=40 && r-l>400)){
                            x=y=-1000;
                        }else if(l>=300 && r<=399 && mid>=185 && mid<233 && b-t<13){
                            float k=std::min(1.f,(width-124)/220);
                            if(mid<197)x=y=-1000;
                            else{
                                float end=mid<209?145:mid<221?51:0;
                                x=right-4+(x-398-end)*k;
                                y=229+(y-(mid<209?203.1f:mid<221?214.2f:225.3f))*k;
                            }
                        }else{
                            const bool notes=f.dekPage==Frame::Notebook;
                            const float k=std::min(.816f,(width*.5f-12)/(notes?246:226));
                            if(l>400 && r<=414){
                                x=right-4+(x-413.33f)*k;
                                y=121.5f+(y-136)*k;
                            }else if((l+r)*.5f<207){
                                // Move the completion seal into its own
                                // margin, preserving its animated layers.
                                if(notes && d.params.width==512 && d.params.height==128 &&
                                   std::abs((l+r)*.5f-95.7f)<.2f && r-l>35 && r-l<52){
                                    x=2+(x-95.7f)*.45f;
                                    y=mid+(y-mid)*.45f;
                                }
                                x=200-width*.25f+(x-(notes?86:95))*k;
                                y=121.5f+(y-136)*k;
                            }else{
                                // Center the timeline and description as a unit.
                                float detail=std::min(1.f,(width*.5f-16)/198);
                                x=200+width*.25f+(x-304)*detail;
                                y=121.5f+(y-103)*detail;
                            }
                        }
                    }else if(book && b-t>=239 && r-l>=425){
                        x=200+(x-200)*width/(r-l);
                    }else if(b<=40.1f && t>=0 && r-l>=398){
                        x=200+(x-200)*width/400;
                        y-=5.81f;
                    }else if(t>=0 && b<=28.1f && l>=260){
                        x=right+(x-400)*.83f;
                        y=12.45f+(y-14)*.83f;
                    }else if(t>=0 && b<=(book?29.1f:28.1f) && l>=0 && r<=160){
                        x=left+4+(x-6)*.83f;
                        y=2.29f+(y-4)*.83f;
                    }else if(book){
                        // One canvas for both Notebook pages. Keep whole rows, glyphs
                        // and their highlights together even during a vertical scroll.
                        constexpr float design=240.f*16/9;
                        const float k=std::min(1.f,width/design);
                        if(l>400 && r<=414)x=right+(x-design*.5f-200);
                        else if(l>=300 && t>=184){
                            x=right+x-400;
                        }else{
                            const float side=(l+r)*.5f<207?-1.f:1.f;
                            x=200+(x-200)*k+side*(width-design*k)*.25f;
                            y=32+(y-32)*k;
                        }
                    }else{
                        if(!d.params.width && b-t>=239)x=200+(x-200)*width/432;
                        else if(t>=30 && b<=65 && r<=161){x+=left+3;y-=5.81f;}
                        else if(t>=210 && l>=290)x+=right-400;
                        else x=200+(x-200)*std::min(1.f,width/400);
                    }
                    p[0]=x;p[1]=y;
                }
            }
        }
    }
    void project(Draw::Constants& p,const Draw& d)const{
        const float design=book?240.f*16/9:400.f;
        const float k=(d.marker==menuBatch || d.marker==InventorySkin::marker)?1:std::min(1.f,width/design);
        for(int i=0;i<4;++i){
            p.projection[1][i]=432*k*p.projection[1][i]/width;
            p.projection[0][i]*=k;
        }
    }
};
}
