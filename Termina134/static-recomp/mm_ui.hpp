// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm_fog.hpp"
#include "mm_colors.hpp"
#include "mm_layout.hpp"
#include "port/materials.hpp"
#include "port/pixels.hpp"
#include <bit>
#ifdef _WIN32
#include "mm_pixel_cache.hpp"
#endif
namespace saria::port {
struct MmInterface {
#ifdef _WIN32
    // Keep UI atlases separate from the scene's changing animation textures.
    // Revalidate the encoded bytes even after a queued transfer has drained.
    MmPixelCache livePixels;
#endif
    void decode(U address,const unsigned char* src,U w,U h,U fmt,U* dst){
#ifdef _WIN32
        livePixels.expand(address,src,w,h,fmt,dst);
#else
        expandPixels(src,w,h,fmt,reinterpret_cast<unsigned char*>(dst));
#endif
    }
    MmFog fog;
    const char* failure="";
    U uncompiled{},historyReads{};
    // The SDK's half-resolution transfer runs after drawing. Only a quad
    // sampling that exact target should use the previous upper screen.
    void capture(Frame& frame,U src,U dest,U w,U h){
        if(!src || !dest || src==dest || w!=512 || h!=400)return;
        for(const auto& e:frame.images){
            if(e.source!=dest || e.format!=0x14016752 || e.width!=256 || e.height!=256)continue;
            for(const auto& d:frame.draws){
                const U offset=uiOffset(d.params.flags);
                if(d.screen || !offset || d.params.width!=e.width || d.params.height!=e.height ||
                   d.params.texel!=e.offset || Wide(offset)+9>=frame.pixels.size())continue;
                frame.pixels[offset+9]|=0x8000u;
                ++historyReads;
            }
        }
    }
    bool fail(const char* s){failure=s;return false;}
    // A UI draw can reference a transfer destination before the SDK has
    // submitted its staging buffer. Decode those ranges after drainCopies
    // in queue order, so a first use cannot sample the former occupant.
    // Keep unrelated snapshots and prepared atlas data immutable.
    template<class Copies>
    bool finishUploads(const Memory& ram,Frame& frame,const Copies& copies){
        if(copies.empty())return true;
        for(const auto& e:frame.images){
            if(e.compiledKey || (e.offset&(preparedTexture|atlasTexture)))continue;
            const U bytes=textureBytes(e.width,e.height,e.format);
            if(!bytes || !std::any_of(copies.begin(),copies.end(),[&](const auto& cp){
                return cp.bytes && Wide(cp.destination)<Wide(e.source)+bytes &&
                       Wide(e.source)<Wide(cp.destination)+cp.bytes;
            }))continue;
            const auto* src=ram.at(e.source,bytes);
            if(!src || Wide(e.offset)+Wide(e.width)*e.height>frame.pixels.size())
                return fail("UI upload range");
            decode(e.source,src,e.width,e.height,e.format,frame.pixels.data()+e.offset);
        }
        return true;
    }
    bool image(const Memory& ram,Frame& f,U handle,Draw::Constants& dst,U& sampling){
        if(!handle)return true;
        if(!ram.at(handle,44))return fail("UI image descriptor");
        const U pointer=ram.get(handle+24),dims=ram.get(handle+28),format=ram.get(handle+36);
        if(!pointer)return true;
        constexpr U formats[]={0x14016752,0x14016754,0x80346752,0x83636754,0x80336752,0x14016758,
            0,0x14016756,0x14016757,0x67606758,0x67616756,0x67616757,0x675a,0x675b};
        if(format>=std::size(formats))return fail("UI texture format");
        U fmt=formats[format],w=dims&65535,h=dims>>16,bytes=textureBytes(w,h,fmt);
        const auto* pixels=ram.at(pointer,bytes);
        if(!bytes || !pixels)return fail("UI texture range");
        U flags=ram.get(handle+8);
        sampling|=samplerWrap((flags>>16)&3,flags>>24)|((flags&255)==1?linearFilter:0);
        dst.width=w;dst.height=h;
        for(const auto& e:f.images)if(e.source==pointer && e.width==w && e.height==h && e.format==fmt){
            dst.texel=e.offset;return true;
        }
        if(f.pixels.size()+w*h>4194304)return fail("UI texture budget");
        dst.texel=f.pixels.size();f.pixels.resize(dst.texel+w*h);
        decode(pointer,pixels,w,h,fmt,f.pixels.data()+dst.texel);
        f.images.push_back({pointer,w,h,dst.texel,fmt});
        return true;
    }
    bool submit(const Memory& ram,Frame& frame,U node,const float (*u)[4]){
        UiLayout layout{};
        if(!mmLayout(ram,node,layout,&failure)){
            if(ram.at(node,0x594)){
                const U material=ram.get(node+0x584),instance=ram.get(node+0x588);
                const U desc=ram.at(material,4)?ram.get(material):0;
                printf("%s node=%x material=%x instance=%x count=%x capacity=%x flags=%x vertex=%x index=%x\n",
                       failure,node,material,instance,ram.at(instance,0x248)?ram.get(instance+0x244):0,
                       ram.at(desc,32)?ram.get(desc+12):0,ram.at(desc,32)?ram.get(desc+28):0,
                       ram.get(node+0x60),ram.get(node+0x64));
            }
            return false;
        }
        if(!layout.count)return true;
        const U material=ram.get(node+0x584),instance=ram.get(node+0x588),desc=ram.get(material);
        const U state=ram.get(desc+32),options=ram.get(desc+28),count=ram.get(desc+36);
        const U blend=state&65535,depth=state>>16;
        if(blend>3 || depth>3 || count>6)return fail("UI pipeline");
        UiProgram program{};
        if(count)program=uiProgram(ram.at(desc+40,count*40),count);
        if(count && !program.program)++uncompiled;
        Draw d{};UiData ui{};
        d.marker=node;d.first=frame.vertices.size();d.count=layout.count;
        d.params.flags=(layout.topology==4?2:0)|(blend==2?4:0);
        d.uiState=blend|(depth<<2)|((options&4)?0:16);
        memcpy(d.params.projection,u,64);memcpy(d.params.model,u+20,48);
        memcpy(ui.view,u+4,48);
        ui.program=program.program;
        for(U i=0;i<6;++i){
            if(!ram.at(instance+0x24c+16*i,16))return fail("UI constants");
            for(U j=0;j<4;++j){
                float v=std::bit_cast<float>(ram.get(instance+0x24c+16*i+4*j));
                if(std::isfinite(v))ui.colors[i]|=U(std::clamp(v,0.f,1.f)*255+.5f)<<(8*j);
            }
        }
        if(!image(ram,frame,ram.get(material+0x1e0),d.params,d.sampling))return false;
        if(program.second){
            Draw::Constants second{};
            if(!image(ram,frame,ram.get(material+0x1e4),second,ui.sampling))return false;
            ui.image=second.texel;ui.width=second.width;ui.height=second.height;
        }
        const U environment=ram.get(node+0x58c);
        if((options&1) && environment && (!ram.at(environment,0x6c) ||
           !fog.capture(ram,frame,ram.get(environment+0x68),ui.fog)))return fail("UI fog");
        ui.sampling|=7u<<16;
        U at=frame.pixels.size();
        d.params.flags|=(at+1)<<3;
        frame.pixels.resize(at+sizeof(ui)/4);
        memcpy(frame.pixels.data()+at,&ui,sizeof(ui));
        for(U i=0;i<layout.count;++i){
            const U id=mmUiIndex(ram,layout,i);
            if(id>=layout.capacity)return fail("UI index");
            auto plane=[&](U j){return ram.at(layout.base+layout.offsets[j]+id*layout.strides[j],layout.strides[j]);};
            Vertex v{};
            memcpy(v.position,plane(0),12);
            if(layout.strides[2]){
                memcpy(v.color,plane(2),16);
                for(U k=0;k<4;++k)v.color[k]*=u[8][k];
            }else memcpy(v.color,u[8],16);
            float src[2]{};
            if(layout.strides[3])memcpy(src,plane(3),8);
            for(U j=0;j<2;++j){
                auto affine=[&](U row){return u[row][0]*src[0]+u[row][1]*src[1]+u[row][3];};
                v.uv[j]=affine(10+j);
                if(program.second)v.uv1[j]=affine(14+j);
            }
            MmColors::mapMarker(d.params,program.program,v);
            frame.vertices.push_back(v);
        }
        frame.draws.push_back(d);
        return true;
    }
};
}
