// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../frame.hpp"
#include "oot3d/hd_font_data.h"
#include "oot3d/hd_font_thin_data.h"
#include <array>
#include <string_view>

namespace saria::port {
// The pause UI is made of ordinary textured triangles. One small immutable
// coverage sheet serves all pages, languages, resolutions and anchor groups.
struct PauseArt {
    static constexpr U width=1024,height=512;
    struct Glyph {unsigned x{},y{},left{},advance{};};
    std::array<Glyph,256> glyphs{};
    std::shared_ptr<const Atlas> sheet;
    template<class Records,class Runs> PauseArt(const Records& records,const Runs& runs){
        auto pixels=std::make_shared<Atlas>(width*height,0x00ffffff);
        unsigned n=0;
        for(const auto& r:records){
            if(r.code>=256 || (r.code>126 && std::u32string_view(U"Ééáñèêíóúâôûîöàç").find(r.code)==std::u32string_view::npos))continue;
            if(n>=112)break;
            const unsigned x=(n%16)*64,y=(n/16)*64;
            glyphs[r.code]={x,y,4u*r.left,4u*r.width+3};++n;
            unsigned k=0;
            for(unsigned i=r.offset;i<r.offset+r.size;i+=2)
                for(unsigned j=0;j<runs[i];++j,++k)
                    (*pixels)[(y+k/64)*width+x+k%64]|=U(runs[i+1])<<24;
        }
        // A white texel, an antialiased disc and a soft-edged line. Tint
        // and interpolate at output resolution, never scale a page bitmap.
        for(int y=0;y<64;++y)for(int x=0;x<64;++x){
            const unsigned i=(448+y)*width+x;
            // Keep a transparent gutter even when linear filtering
            // rounds a coordinate past the disc's left edge.
            if(x>8 && x<56)(*pixels)[i]=0xffffffff;
            auto mask=[](float a){return 0xffffffu | (U(255*std::clamp(a,0.f,1.f))<<24);};
            (*pixels)[i+64]=mask(31.7f-std::hypot(x-31.5f,y-31.5f));
            // Quarter-disc coverage with a one-pixel guard. Unlike a
            // polygon bevel this stays circular at any display scale.
            (*pixels)[i+192]=mask((61.5f-std::hypot(62.f-x,62.f-y))/3.f+.5f);
            (*pixels)[i+256]=mask(1.f-std::hypot(x-31.5f,y-31.5f)/31.f);
            float radius=std::hypot(x-31.5f,y-31.5f);
            for(unsigned j=0;j<4;j++)
                (*pixels)[i+320+j*64]=mask(std::min(31.7f-radius,radius-30.f+3.1f*j));
            // Empty heart-piece socket and the negative mask for rounded
            // corners over the map, both at the same coverage resolution.
            float side=std::abs(x-31.5f);
            // Same pair of cubic lobes as Termina's AtlasView, sampled in
            // its local coordinate system. Use independent coverage masks
            // so fractional hearts clip the colour without clipping the rim.
            float px=side*.5f,py=(y-31.5f)*.5f;
            float distance=40,ax=0,ay=11;
            bool inside=false;
            for(int j=1;j<=48;++j){
                float t=j/48.f,s=1-t;
                float bx=3*s*t*(20*s+9*t),by=11*s*s*s-6*s*s*t-48*s*t*t-7*t*t*t;
                float dx=bx-ax,dy=by-ay;
                float k=std::clamp(((px-ax)*dx+(py-ay)*dy)/(dx*dx+dy*dy),0.f,1.f);
                distance=std::min(distance,std::hypot(px-ax-k*dx,py-ay-k*dy));
                if((ay>py)!=(by>py) && px<ax+dx*(py-ay)/dy)inside=!inside;
                ax=bx;ay=by;
            }
            (*pixels)[i+704]=mask(.5f+2*(inside?distance:-distance));
            (*pixels)[i+768]=mask(.5f+2*(1.25f-distance));
            (*pixels)[i+832]=mask(.5f+2*(3-distance));
            float lobe=16.7f-std::hypot(side-14.5f,y-23.5f);
            // Continue both lobes along their common 45 degree tangents.
            if(y>=24 && side<14.5f)lobe=1;
            (*pixels)[i+576]=mask(y<36?lobe:(61.62f-y-side)*.7071f);
            (*pixels)[i+640]=mask((std::hypot(62.f-x,62.f-y)-61.5f)/3.f+.5f);
            if(x>6 && x<58)(*pixels)[i+128]=mask((31.5f-std::abs(y-31.5f))/13.f);
        }
        sheet=std::move(pixels);
    }
    static const PauseArt& get(bool light=false){
        using namespace OOT3D::HDFont;
        if(light){
            static const PauseArt narrow(ThinArtwork::Records,ThinArtwork::Runs);
            return narrow;
        }
        static const PauseArt full(Artwork::Records,Artwork::Runs);
        return full;
    }
};
struct PauseBrush {
    enum Anchor : unsigned char { Left,Right,Middle,Across,Actions,Equip,Chart,Dungeon };
    Frame& f;
    const PauseArt& art;
    Draw draw{};
    Anchor anchor=Left;
    float dx{},dy{},opacity=1;
    static constexpr U gold=0xf4cf87,cream=0xfff6dd,bronze=0xa77c40,ink=0x0c1714;
    PauseBrush(Frame& frame,U texture,bool light=false):f(frame),art(PauseArt::get(light)){
        draw.marker=Draw::pauseArt;
        draw.first=U(f.vertices.size());
        draw.sampling=8192;
        auto& p=draw.params;
        p.width=PauseArt::width;p.height=PauseArt::height;p.flags=2;p.texel=texture;
        p.model[0][0]=p.model[1][1]=p.model[2][2]=1;
        p.projection[0][1]=-1.f/120;p.projection[0][3]=1;
        p.projection[1][0]=-1.f/200;p.projection[1][3]=1;
        p.projection[2][3]=-.5f;p.projection[3][3]=1;
    }
    void origin(Anchor a,float x=0,float y=0){anchor=a;dx=x;dy=y;}
    void quad(float x,float y,float w,float h,U top,U bottom,float u=32,float v=480,
              float sw=0,float sh=0,float skewX=0,float skewY=0){
        for(int i:{0,1,2,2,1,3}){
            Vertex a{};
            bool r=i&1,b=i&2;
            a.position[0]=dx+x+(r?w:0)+(b?skewX:0);
            a.position[1]=dy+y+(b?h:0)+(r?skewY:0);
            a.joints[0]=anchor;
            a.uv[0]=(u+(r?sw:0))/PauseArt::width;
            a.uv[1]=1-(v+(b?sh:0))/PauseArt::height;
            U c=b?bottom:top;
            a.color[0]=(c>>16)/255.f;a.color[1]=((c>>8)&255)/255.f;
            a.color[2]=(c&255)/255.f;a.color[3]=opacity;
            f.vertices.push_back(a);
        }
        draw.count+=6;
    }
    void line(float x,float y,float X,float Y,float weight=.65f,U color=gold){
        float k=weight*.74f/std::max(.01f,std::hypot(X-x,Y-y));
        float a=(y-Y)*k,b=(X-x)*k;
        quad(x-a,y-b,X-x,2*b,color,color,142,448,24,64,2*a,Y-y);
    }
    void diamond(float x,float y,float r,U color=gold){
        quad(x,y-r,r,r,color,color,32,480,0,0,-r,r);
    }
    void disc(float x,float y,float r,U color){
        quad(x-r,y-r,2*r,2*r,color,color,64.5f,448.5f,63,63);
    }
    void box(float x,float y,float w,float h,float r,U a,U b){
        if(w<=0 || h<=0)return;
        r=std::min({r,w*.5f,h*.5f});
        if(r<=0){quad(x,y,w,h,a,b);return;}
        auto blend=[&](float t){
            U c=0;
            for(int i:{0,8,16})c|=U(.5f+std::lerp(float((a>>i)&255),float((b>>i)&255),t))<<i;
            return c;
        };
        // Use precisely shared endpoints and colours. All four corners
        // sample the same quadrant, reflected around the centre of the box.
        const U c=blend(r/h),d=blend(1-r/h);
        auto end=[&](float Y,U first,U last,bool lower){
            float v=lower?510.5f:448.5f,span=lower?-62:62;
            quad(x,Y,r,r,first,last,192.5f,v,62,span);
            if(w>2*r)quad(x+r,Y,w-2*r,r,first,last);
            quad(x+w-r,Y,r,r,first,last,254.5f,v,-62,span);
        };
        end(y,a,c,false);
        if(h>2*r)quad(x,y+r,w,h-2*r,c,d);
        end(y+h-r,d,b,true);
    }
    void glow(float x,float y,float r,U tint,float alpha){
        const float prior=opacity;
        opacity*=alpha;
        quad(x-r,y-r,2*r,2*r,tint,tint,256.5f,448.5f,63,63);
        opacity=prior;
    }
    void triangle(float x,float y,float r,U color){
        quad(x,y,0,r*1.73f,color,color);
        auto* v=&f.vertices[f.vertices.size()-6];
        for(int i:{2,3})v[i].position[0]-=r;
        v[5].position[0]+=r;
    }
    void ring(float x,float y,float r,float thickness,U color){
        // Sample a ring from the coverage sheet; the centre is transparent.
        float ratio=std::clamp(thickness/r,.04f,.35f);
        unsigned i=unsigned(std::round((ratio-.04f)*10));
        quad(x-r,y-r,2*r,2*r,color,color,320.5f+64*i,448.5f,63,63);
    }
    void outline(float x,float y,float w,float h,float radius,U color){
        const float r=std::min({radius,w/2,h/2}),t=r*.15f;
        for(int i=0;i<2;i++){
            const float start=i?416.f:384.5f;
            float span=31.5f;
            // Adjacent quarter arcs and tangents have matching thickness.
            quad(x+(w-r)*i,y,r,r,color,color,start,448.5f,span,31.5f);
            quad(x+(w-r)*i,y+h-r,r,r,color,color,start,480.f,span,31.5f);
            if(w>2*r)quad(x+r,y+(h-t)*i,w-2*r,t,color,color);
            if(h>2*r)quad(x+(w-t)*i,y+r,t,h-2*r,color,color);
        }
    }
    void frame(float x,float y,float w,float h,U border,U a,U b,float r=2,float t=.55f){
        box(x,y,w,h,r,border,border);
        box(x+t,y+t,w-2*t,h-2*t,r-t,a,b);
    }
    void text(std::u32string_view str,float x,float y,float size,float limit,U color=cream,bool left=false){
        const auto& glyphs=art.glyphs;
        auto lookup=[&](char32_t c){
            if(c==' ')return PauseArt::Glyph{0,0,0,21};
            if(c>=256 || !glyphs[c].advance)c=c==U'É'?'E':c==U'é'?'e':c==U'á'?'a':c==U'ñ'?'n':'?';
            return glyphs[c];
        };
        float width=0;
        for(auto c:str)width+=lookup(c).advance;
        if(!width)return;
        float k=std::min(size/64,limit/width);
        for(int shadow:{1,0}){
            float pos=left?x:x-width*k/2;
            U tint=shadow?0x090c09:color;
            for(auto c:str){
                auto g=lookup(c);
                if(c!=' ')quad(pos-g.left*k,y-32*k+shadow*.65f,64*k,64*k,tint,tint,g.x,g.y,64,64);
                pos+=g.advance*k;
            }
        }
    }
    void emblem(unsigned n,float x,float y,float scale){
        auto stroke=[&](float a,float b,float c,float d){
            line(x+a*scale,y+b*scale,x+c*scale,y+d*scale,.77f*scale);
        };
        // Same shield, satchel and folded chart as the MM3D tabs.
        if(n==0){
            for(float s:{-1.f,1.f}){
                stroke(0,-5.3f,4.5f*s,-3.8f);
                stroke(4.5f*s,-3.8f,4.2f*s,.7f);
                stroke(4.2f*s,.7f,2.9f*s,3);
                stroke(2.9f*s,3,0,5.3f);
            }
            diamond(x,y,2.2f*scale);diamond(x,y,.8f*scale,ink);
        }else if(n==1){
            for(float s:{-1.f,1.f}){
                stroke(s*2.3f,-2.7f,s*2.3f,-4.1f);
                stroke(s*2.3f,-4.1f,s*1.5f,-4.8f);
                stroke(s*4.65f,-2.7f,s*4.65f,3.8f);
                stroke(s*4.65f,3.8f,s*3.85f,4.6f);
                stroke(s*4.65f,.2f,s*1.1f,1.5f);
            }
            stroke(-1.55f,-4.8f,1.55f,-4.8f);
            stroke(-5,-2.7f,5,-2.7f);stroke(-3.9f,4.6f,3.9f,4.6f);
            box(x-1.15f*scale,y,2.3f*scale,2.4f*scale,.45f*scale,gold,gold);
        }else{
            for(float t:{-4.2f,4.2f}){
                stroke(-5,t+.8,-1.8,t-.8);stroke(-1.8,t-.8,1.8,t+.8);stroke(1.8,t+.8,5,t-.8);
            }
            for(float p:{-5.f,-1.8f,1.8f,5.f}){
                float t=(p==-5 || p==1.8f)?.8f:-.8f;
                stroke(p,t-4.2f,p,t+4.2f);
            }
        }
    }
    void flourish(float x,float y,float w){
        diamond(x,y,3.7);diamond(x,y,1.5,ink);
        for(int s:{-1,1}){
            line(x+s*5,y,x+s*w,y,.42f,bronze);
            diamond(x+s*w,y,1);
            line(x+5*s,y,x+11*s,y-2,.6f);line(x+11*s,y-2,x+15*s,y-1.8f,.6f);
            line(x+15*s,y-1.8f,x+11*s,y,.6f);
        }
    }
};
} // namespace saria::port
