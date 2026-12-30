// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "offline/assets.hpp"
#include "port/pixels.hpp"
#include <array>
#include <bit>
#include <span>

namespace saria::port {
// Decode only the active statue cell of the installed game's world map.
// The source is the same read-only pack used by the title. No disk cache.
struct MapOwl {
    static constexpr U width=20, height=16;
    using Pixels=std::array<int32_t,width*height>;
    static bool decode(std::span<const unsigned char> gar,Pixels& out){
        using Bytes=decltype(gar);
        constexpr char name[]="world_map_base00.ctxb";
        constexpr U stride=512, length=stride*256;
        auto word=[](Bytes bytes,size_t pos){
            U v;std::memcpy(&v,bytes.data()+pos,sizeof(v));return v;
        };
        if(gar.size()<32 || std::memcmp(gar.data(),"GAR\2",4) || word(gar,4)!=gar.size())return false;
        const U count=word(gar,8)>>16;
        const size_t records=word(gar,16),offsets=word(gar,20);
        if(records+12*count>gar.size() || offsets+4*count>gar.size())return false;
        for(U i=0;i<count;++i){
            const size_t entry=records+12*i, key=word(gar,entry+8);
            if(key+sizeof(name)>gar.size() || std::memcmp(gar.data()+key,name,sizeof(name)))continue;
            const size_t start=word(gar,offsets+4*i),size=word(gar,entry);
            if(size<72 || start+size>gar.size())return false;
            const auto image=gar.subspan(start,size);
            const size_t payload=word(image,20);
            if(std::memcmp(image.data(),"ctxb",4) || word(image,4)!=size || word(image,8)!=1 ||
               word(image,16)!=24 || std::memcmp(image.data()+24,"tex ",4) ||
               word(image,36)<length || word(image,44)!=(256u<<16|stride) ||
               word(image,48)!=0x675b || payload<72 || payload+length>size)return false;
            // The live map uses UV (440,432)..(460,448) with wrapped V.
            // ETC1A4 is tiled in 8x8 blocks. Both origin coordinates are aligned.
            bool visible=false;
            for(U ty=0;ty<height;ty+=8)for(U tx=0;tx<width;tx+=8){
                const auto* tile=image.data()+payload+(176+ty)*stride+(440+tx)*8;
                std::array<U,64> rgba;
                expandPixels(tile,8,8,0x675b,reinterpret_cast<unsigned char*>(rgba.data()));
                for(U y=0;y<8;++y)for(U x=0;x<8 && tx+x<width;++x){
                    const U p=rgba[8*y+x];
                    visible|=(p>>24)!=0;
                    out[(ty+y)*width+tx+x]=std::bit_cast<int32_t>(
                        (p&0xff00ff00)|((p&255)<<16)|((p>>16)&255));
                }
            }
            return visible;
        }
        return false;
    }
    static bool load(const Assets& assets,U language,Pixels& out){
        const char* path=language==2?"layout/US_French/Joker.Main.Play.SubMenu.gar":
                         language==5?"layout/US_Spanish/Joker.Main.Play.SubMenu.gar":
                                     "layout/US_English/Joker.Main.Play.SubMenu.gar";
        Wide bytes{};
        auto* data=saria_asset(&assets,path,&bytes);
        return data && decode({data,size_t(bytes)},out);
    }
};
}
