// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <gdiplus.h>
#include <vector>
#include <unordered_map>
#include <string>
#include <cmath>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "imstb_truetype.h"
namespace desktop {
using namespace Gdiplus;
// Only accept bundled, trusted typefaces. Font bytes have module lifetime.
struct Face {
    stbtt_fontinfo info{};
    int asc{},desc{};
    bool hinted;
    explicit Face(int id):hinted(id==204){
        auto h=FindResourceW(nullptr,MAKEINTRESOURCEW(id),MAKEINTRESOURCEW(10));
        auto p=h?static_cast<const BYTE*>(LockResource(LoadResource(nullptr,h))):nullptr;
        if(!p||!stbtt_InitFont(&info,p,0))throw std::runtime_error("Missing font resource");
        stbtt_GetFontVMetrics(&info,&asc,&desc,nullptr);
    }
    static const Face& get(int id){
        static const Face serif(203),sans(204),atlas(205);
        return id==203?serif:id==204?sans:atlas;
    }
    float at(float size)const{return stbtt_ScaleForMappingEmToPixels(&info,size);}
    // Android TextView positions Roboto glyphs on a pixel grid. Measure
    // with the same advances that we use when drawing each line.
    float advancePx(int advance,float scale)const{
        return hinted?std::round(advance*scale):advance*scale;
    }
    float measure(const std::wstring& s,float size,float tracking=0)const{
        int last=0;float pixels=0,scale=at(size);
        for(wchar_t ch:s){
            int glyph=stbtt_FindGlyphIndex(&info,ch),advance;
            stbtt_GetGlyphHMetrics(&info,glyph,&advance,nullptr);
            if(last&&tracking<.05f)pixels+=scale*stbtt_GetGlyphKernAdvance(&info,last,glyph);
            pixels+=advancePx(advance,scale);last=glyph;
        }
        return pixels+std::max(0,int(s.size())-1)*tracking*size;
    }
    void draw(Graphics& g,const std::wstring& s,RectF rect,float size,DWORD color,
              float tracking=0,bool left=false,bool fit=true,float shadow=0)const{
        if(s.empty()||rect.Width<=0||rect.Height<=0)return;
        Matrix m;g.GetTransform(&m);
        PointF pts[]={{rect.X,rect.Y},{rect.GetRight(),rect.GetBottom()}};
        m.TransformPoints(pts,2);
        float w=pts[1].X-pts[0].X,h=pts[1].Y-pts[0].Y;
        if(w<=0||h<=0)return;
        size=std::max(1.f,std::nearbyint(size*h/rect.Height));
        // TextView with includeFontPadding=false rounds ascent and descent
        // separately. Expanding both edges by a pixel silently shrinks labels.
        if(fit)while(size>1&&(measure(s,size,tracking)>w||
             std::round(asc*at(size))-std::round(desc*at(size))>h+.5f))--size;
        float scale=at(size);
        float width=measure(s,size,tracking);
        float x=pts[0].X+(left?0:(w-width)*.5f);
        int baseline=int(std::round(pts[0].Y+(h+std::round(asc*scale)+std::round(desc*scale))*.5f));
        int margin=int(std::ceil(size*.3f+shadow*2))+2;
        int bw=int(std::ceil(width))+2*margin,bh=int(std::ceil(size*1.5f))+2*margin;
        int tx=int(std::floor(x))-margin,ty=baseline-int(std::ceil(size*1.15f))-margin;
        std::vector<BYTE> gray(size_t(bw)*bh);
        int last=0;
        for(wchar_t ch:s){
            int glyph=stbtt_FindGlyphIndex(&info,ch),advance;
            stbtt_GetGlyphHMetrics(&info,glyph,&advance,nullptr);
            if(last&&tracking<.05f)x+=scale*stbtt_GetGlyphKernAdvance(&info,last,glyph);
            int l,t,r,b;
            float shift=hinted?0:x-std::floor(x);
            stbtt_GetGlyphBitmapBoxSubpixel(&info,glyph,scale,scale,shift,0,&l,&t,&r,&b);
            int dx=int(hinted?std::round(x):std::floor(x))-tx+l,dy=baseline-ty+t;
            if(r>l&&b>t&&dx>=0&&dy>=0&&dx+r-l<=bw&&dy+b-t<=bh){
                // Scrolling and sliding change screen coordinates but not
                // hinted glyphs. Cache only integral, unshifted Roboto masks.
                if(hinted&&size<=96){
                    static thread_local std::unordered_map<unsigned,std::vector<BYTE>> masks;
                    if(masks.size()>=2048)masks.clear();
                    auto& mask=masks[(unsigned(size)<<16)|unsigned(glyph)];
                    if(mask.empty()){
                        mask.resize((r-l)*(b-t));
                        stbtt_MakeGlyphBitmapSubpixel(&info,mask.data(),r-l,b-t,r-l,scale,scale,0,0,glyph);
                    }
                    for(int row=0;row<b-t;++row)
                        std::copy_n(mask.data()+row*(r-l),r-l,gray.data()+(dy+row)*bw+dx);
                }else stbtt_MakeGlyphBitmapSubpixel(&info,gray.data()+dy*bw+dx,r-l,b-t,bw,scale,scale,shift,0,glyph);
            }
            last=glyph;x+=advancePx(advance,scale)+size*tracking;
        }
        auto old=g.Save();g.ResetTransform();
        g.SetInterpolationMode(InterpolationModeNearestNeighbor);g.SetPixelOffsetMode(PixelOffsetModeHalf);
        std::vector<DWORD> rgba(size_t(bw)*bh);
        auto layer=[&](const std::vector<BYTE>& coverage,DWORD rgb,int offset){
            for(size_t i=0;i<coverage.size();++i){
                unsigned a=(coverage[i]*(rgb>>24)+127)/255;
                rgba[i]=(a<<24)|((((rgb&0xff00ff)*a+0x800080)>>8)&0xff00ff)|((((rgb&0xff00)*a+0x8000)>>8)&0xff00);
            }
            Bitmap bm(bw,bh,4*bw,PixelFormat32bppPARGB,(BYTE*)rgba.data());
            g.DrawImage(&bm,tx,ty+offset,bw,bh);
        };
        if(shadow>0){
            auto blur=gray,tmp=gray;
            int r=std::max(1,int(shadow*.55f));
            for(int pass=0;pass<3;pass++){
                for(int y=0;y<bh;y++){
                    int sum=0;
                    for(int x=-r;x<bw;++x){
                        if(x+r<bw)sum+=blur[y*bw+x+r];
                        if(x>r)sum-=blur[y*bw+x-r-1];
                        if(x>=0)tmp[y*bw+x]=sum/(r*2+1);
                    }
                }
                for(int x=0;x<bw;x++){
                    int sum=0;
                    for(int y=-r;y<bh;++y){
                        if(y+r<bh)sum+=tmp[(y+r)*bw+x];
                        if(y>r)sum-=tmp[(y-r-1)*bw+x];
                        if(y>=0)blur[y*bw+x]=sum/(r*2+1);
                    }
                }
            }
            layer(blur,0xa400100c,int(std::round(shadow/4)));
        }
        layer(gray,color,0);
        g.Restore(old);
    }
};
}
