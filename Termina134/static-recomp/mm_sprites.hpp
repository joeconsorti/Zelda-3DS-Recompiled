// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm_ui.hpp"
#ifdef _WIN32
#include "mm_pixel_cache.hpp"
#endif
namespace saria::port {
// The menu renderer issues sprites in batches with four rows per quad,
// texture coordinate rows counted down from the end of a 96-row bank.
// The prior batch is flushed *inside* the texture setter before it returns.
struct MmSprites {
#ifdef _WIN32
    MmPixelCache livePixels;
#endif
    struct Texture {U source{},width{},height{},format{};} current,pending;
    U batches{},sprites{},modulate=0xffffffff;
    // GL components and the SDK's native formats have different orderings.
    // Already-native formats (including ETC) also pass through this setter.
    static constexpr U textureFormat(U fmt,U type){
        switch(fmt){
            case 0x1906:fmt=0x6757;break; // alpha
            case 0x1907:fmt=0x6754;break; // RGB
            case 0x1908:fmt=0x6752;break; // RGBA
            case 0x1909:fmt=0x6756;break; // luminance
            case 0x190a:fmt=0x6758;break; // luminance + alpha
        }
        return (fmt==0x675a || fmt==0x675b)?fmt:fmt|(type<<16);
    }
    void prepare(const Memory& ram,const U* r){
        pending={};
        const U a=r[2];
        if(r[3] && ram.at(a,20)){
            const U fmt=textureFormat(ram.get(a+12),ram.get(a+16));
            pending={ram.get(a),ram.get(a+4),ram.get(a+8),fmt};
        }
    }
    bool submit(const Memory& ram,Frame& f,U address){
        const auto* src=ram.at(address,0xd50);
        if(!src)return false;
        const U n=ram.get(address+0xc3c);
        if(!n)return true;
        if(n>21 || f.vertices.size()+6*n>1048576)return false;
        Draw d{};
        d.params.flags=2;d.first=f.vertices.size();d.count=6*n;
        d.marker=address;d.uiState=9;
        d.params.model[0][0]=d.params.model[1][1]=1.f;
        memcpy(d.params.projection,src+0xc44,32);
        d.params.projection[3][3]=1.f;
        const bool textured=src[0xd45]!=0;
        // Rev 1 table at 0x6560c4. Modes 1 and 13 share the two-stage
        // program at 0x656134. Its second stage multiplies the textured
        // vertex color by the live RGBA constant, including the fade.
        // Mode 12 uses the same constant with monochrome text coverage.
        const unsigned mode=src[0xd47];
        const bool tint=(mode==1 || mode==13 || mode==12) && modulate!=0xffffffff;
        if(textured){
            auto [ptr,w,h,format]=current;
            // Text batch mode 12 routes the monochrome red channel into
            // alpha. Preserve the same coverage with the native A4/A8 reader.
            if(mode==12 && (format==0x67616756 || format==0x14016756))++format;
            if(!ptr || !w || !h || w>1024 || h>1024)return false;
            d.params.width=w;d.params.height=h;
            d.sampling=linearFilter|0xa00;
            auto match=std::find_if(f.images.begin(),f.images.end(),[&](auto& e){
                return e.source==ptr && e.width==w && e.height==h && e.format==format;
            });
            if(match!=f.images.end())d.params.texel=match->offset;
            else{
                U bytes=textureBytes(w,h,format);
                const auto* data=ram.at(ptr,bytes);
                if(!bytes || !data || f.pixels.size()+w*h>4194304)return false;
                d.params.texel=f.pixels.size();
                f.pixels.resize(f.pixels.size()+w*h);
#ifdef _WIN32
                livePixels.expand(ptr,data,w,h,format,f.pixels.data()+d.params.texel);
#else
                expandPixels(data,w,h,format,reinterpret_cast<unsigned char*>(f.pixels.data()+d.params.texel));
#endif
                f.images.push_back({ptr,w,h,d.params.texel,format});
            }
        }
        for(U i=0;i<n;++i){
            float row[16];memcpy(row,src+0xe4+i*64,sizeof(row));
            for(float v:row)if(!std::isfinite(v))return false;
            if(std::abs(row[0])>95 || row[1]<0 || row[1]>94)return false;
            const U color=U(std::abs(row[0])),uv=U(row[1]);
            float matrix[8];memcpy(matrix,src+0x638+uv*16,32);
            for(U corner:{0u,1u,2u,2u,1u,3u}){
                const float x=corner&1,y=corner>>1;
                Vertex v{};
                for(U j=0;j<2;++j){
                    v.position[j]=row[4+j*4]*x+row[5+j*4]*y+row[7+j*4];
                    if(textured)v.uv[j]=matrix[4*j]*x+matrix[4*j+1]*y+matrix[4*j+2];
                }
                if(textured)v.uv[1]=1.f-v.uv[1];
                U index=color+(row[0]>1.f?corner:0u);
                if(index>95)return false;
                if(color>1)memcpy(v.color,src+0x638+index*16,16);
                else std::fill_n(v.color,4,1.f);
                if(tint){
                    for(U channel=0;channel<4;++channel)
                        v.color[channel]*=((modulate>>(8*channel))&255)/255.f;
                }
                f.vertices.push_back(v);
            }
        }
        f.draws.push_back(d);
        ++batches;sprites+=n;
        return true;
    }
};
}
