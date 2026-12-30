// SPDX-License-Identifier: GPL-2.0-or-later
#include "assets.hpp"
#include <string_view>
namespace saria {
namespace {
struct Record { U name, length; Wide offset, bytes; };
static_assert(sizeof(Record)==24 && std::endian::native==std::endian::little);
Record entry(const unsigned char* p,U i) {
    Record r;
    std::memcpy(&r,p+16+sizeof(Record)*i,sizeof(r));
    return r;
}
std::string_view key(const unsigned char* p,Record r) {
    return {reinterpret_cast<const char*>(p+r.name),r.length};
}
}
extern "C" bool saria_open_assets(Assets* out,const void* data,Wide bytes) {
    if (!out) return false;
    *out={};
    auto p=static_cast<const unsigned char*>(data);
    if (!p || bytes<16 || bytes>(Wide{1}<<32) || std::memcmp(p,"SARPCK01",8)) return false;
    U count, payload;
    std::memcpy(&count,p+8,4);
    std::memcpy(&payload,p+12,4);
    Wide names=16+sizeof(Record)*Wide(count);
    if (names>payload || payload>bytes || payload%16384) return false;
    std::string_view last;
    Wide end=payload;
    for (U i=0;i<count;++i) {
        const auto r=entry(p,i);
        if (!r.length || r.name!=names || r.length>payload-names || r.offset<end ||
            r.offset%16 || r.offset>bytes || r.bytes>bytes-r.offset) return false;
        auto path=key(p,r);
        if (path<=last || path.find('\0')!=path.npos) return false;
        last=path;
        names+=r.length;
        end=r.offset+r.bytes;
    }
    *out={p,count,bytes};
    return true;
}
static U lowerBound(const Assets& assets,std::string_view target){
    U lo=0,hi=assets.count;
    while(lo<hi){
        const U i=lo+(hi-lo)/2;
        if(key(assets.data,entry(assets.data,i))<target)lo=i+1;
        else hi=i;
    }
    return lo;
}
Wide Assets::lowerBoundOffset(const char* path)const{
    if(!data || !path)return bytes;
    const U i=lowerBound(*this,path);
    return i<count?entry(data,i).offset:bytes;
}
extern "C" const unsigned char* saria_asset(const Assets* assets,const char* path,Wide* size) {
    if (!size) return nullptr;
    *size=0;
    if (!assets || !assets->data || !path) return nullptr;
    const std::string_view target=path;
    const U i=lowerBound(*assets,target);
    if(i==assets->count || key(assets->data,entry(assets->data,i))!=target){
        // US object 0x90 (LR 0x33dbc0) uses the older archive name.
        // Resolve all three keys together so the size query, read and
        // registered model slices describe the same imported effect.
        if(target=="actor/object_efc_flash.zar")
            return saria_asset(assets,"actor/zelda_efc_flash.zar",size);
        if(target=="@cmb/actor/object_efc_flash.zar")
            return saria_asset(assets,"@cmb/actor/zelda_efc_flash.zar",size);
        if(target=="@geo/actor/object_efc_flash.zar")
            return saria_asset(assets,"@geo/actor/zelda_efc_flash.zar",size);
        return nullptr;
    }
    const auto record=entry(assets->data,i);
    *size=record.bytes;
    return assets->data+record.offset;
}
}
