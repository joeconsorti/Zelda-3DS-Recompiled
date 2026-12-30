// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "offline/assets.hpp"
#include "vendor/dekui/mm3d/dialogue_storage.h"
#include <cstdint>
#include <cstring>
#include <string_view>
#include <algorithm>
namespace MM3D::LocalDialogue {
struct Change { unsigned destination, source, size; const char* replacement; };
struct Entry {
    unsigned language,id,offset,size;
    std::uint64_t fingerprint;
    unsigned first,last;
};
#include "vendor/dekui/mm3d/dialogue_edits.inc"
inline std::uint32_t read32(const unsigned char* ptr) {
    std::uint32_t result;
    std::memcpy(&result,ptr,4);
    return result;
}
inline unsigned applyArchive(const unsigned char* data, std::size_t size) {
    if(size<16 || std::memcmp(data,"GMSG",4) || read32(data+4)!=1)return 0;
    const auto count=read32(data+8), archive=read32(data+12);
    if(count>20000 || 16+count*20>size)return 0;
    unsigned loaded=0;
    for(const auto& e:entries){
        if(e.language!=archive && !(archive==16 && e.language==2)
          && !(archive==64 && e.language==4) && !(archive==128 && e.language==8))continue;
        unsigned lo=0,hi=count;
        while(lo<hi){
            const auto mid=(lo+hi)/2;
            if((read32(data+16+20*mid)&65535)<e.id)lo=mid+1;
            else hi=mid;
        }
        if(lo==count)continue;
        const auto* row=data+16+20*lo;
        if((read32(row)&65535)!=e.id)continue;
        const auto start=read32(row+12), length=read32(row+16);
        if(start<16+count*20 || start>size || length>size-start || length>e.size)continue;
        // Classic save messages use larger, zero-padded slots in the UI.
        std::uint64_t hash=14695981039346656037ULL;
        for(unsigned i=0;i<e.size;++i)hash=(hash^(i<length?data[start+i]:0))*1099511628211ULL;
        if(hash!=e.fingerprint)continue;
        auto from=storage+e.offset;
        std::memcpy(from,data+start,length);
        for(auto i=e.first;i<e.last;++i){
            const auto& c=changes[i];
            std::memcpy(storage+c.destination,c.replacement?c.replacement:from+c.source,c.size);
        }
        ++loaded;
    }
    return loaded;
}
// Called on the game thread after validating the asset index, before dialogue.
inline unsigned mount(const saria::Assets& assets){
    std::memset(storage,0,sizeof(storage));
    unsigned loaded=0;
    for(unsigned i=0;i<assets.count;++i) {
        const auto* row=assets.data+16+24*i;
        std::string_view key(reinterpret_cast<const char*>(assets.data+read32(row)),read32(row+4));
        if(!key.starts_with("message/")||!key.ends_with(".gmsg"))continue;
        std::uint64_t offset,length;
        std::memcpy(&offset,row+8,8);
        std::memcpy(&length,row+16,8);
        if(offset<=assets.bytes && length<=assets.bytes-offset)
            loaded+=applyArchive(assets.data+offset,length);
    }
    return loaded;
}
}
