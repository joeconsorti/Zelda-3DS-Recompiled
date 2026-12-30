// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include "frame.hpp"
#include <tuple>

namespace saria::port {
// Primitive keys use archive-relative shape and index-list-relative
// byte offsets. These are independent of the game's allocation addresses.
struct GeometryIndex {
    struct Entry {
        U shape,start,count,vertices,offset;
        auto key()const{return std::tuple(shape,start,count);}
    };
    static_assert(sizeof(Entry)==20);
    const unsigned char* directory{};
    const unsigned char* data{};
    U count{};
    Entry get(U i)const{
        Entry e;
        std::memcpy(&e,directory+sizeof(Entry)*i,sizeof(e));
        return e;
    }
    bool open(const unsigned char* src,Wide size){
        *this={};
        if(!src || size<16 || std::memcmp(src,"SARGEO03",8))return false;
        U n,bytes;
        std::memcpy(&n,src+8,4);std::memcpy(&bytes,src+12,4);
        if(!n || 16+20ull*n+bytes!=size)return false;
        GeometryIndex checked{src+16,src+16+20ull*n,n};
        Entry previous{};
        for(U i=0;i<n;++i){
            auto e=checked.get(i);
            if(!e.vertices || e.vertices>e.count || e.count>65535 || e.count%3 || e.offset%4 ||
               Wide(e.offset)+e.vertices*sizeof(Vertex)+2*e.count>bytes ||
               (i && e.key()<=previous.key()))return false;
            previous=e;
        }
        *this=checked;
        return true;
    }
    // Validate once on first materialization, outside the frame submit loop.
    bool copyIndices(const Entry& e,uint16_t* dest)const{
        std::memcpy(dest,data+e.offset+e.vertices*sizeof(Vertex),2*e.count);
        for(U i=0;i<e.count;++i)if(dest[i]>=e.vertices)return false;
        return true;
    }
    bool find(U shape,U start,U length,Entry& result)const{
        auto key=std::tuple(shape,start,length);
        U lo=0,hi=count;
        while(lo<hi){
            U mid=lo+(hi-lo)/2;
            auto e=get(mid);
            if(e.key()==key){result=e;return true;}
            if(e.key()<key)lo=mid+1;
            else hi=mid;
        }
        return false;
    }
};
// Both source and index reside in the immutable asset mapping. A record
// covers one CMB inside a decompressed archive, including its shape table.
struct ModelIndex {
    struct Entry { U offset, size, first, count; };
    static_assert(sizeof(Entry)==16);
    const unsigned char* directory{};
    const unsigned char* keys{};
    U count{};
    GeometryIndex geometry{};
    const unsigned char* mipKeys{};

    static U word(const unsigned char* data){
        U value;
        std::memcpy(&value,data,sizeof(value));
        return value;
    }
    Entry get(U i) const {
        Entry result;
        std::memcpy(&result,directory+sizeof(Entry)*i,sizeof(result));
        return result;
    }
    bool open(const unsigned char* src,Wide bytes,const unsigned char* index,Wide length){
        *this={};
        if(!src || !index || length<16)return false;
        const bool mips=!std::memcmp(index,"SARCMB02",8);
        if(!mips && std::memcmp(index,"SARCMB01",8))return false;
        const U models=word(index+8),names=word(index+12);
        if(!models || 16+16ull*models+(mips?128ull:64ull)*names!=length)return false;
        ModelIndex checked{index+16,index+16+16ull*models,models};
        if(mips)checked.mipKeys=checked.keys+64ull*names;
        Wide end=0,first=0;
        for(U i=0;i<models;++i){
            const auto e=checked.get(i);
            if(e.offset<end || e.size<68 || Wide(e.offset)+e.size>bytes ||
               e.first!=first || first+e.count>names)return false;
            const auto* header=src+e.offset;
            U tex=word(header+44);
            if(std::memcmp(header,"cmb ",4) || word(header+4)!=e.size || word(header+8)!=6 ||
               tex+12ull+36ull*e.count>e.size || std::memcmp(header+tex,"tex ",4) ||
               word(header+tex+8)!=e.count)return false;
            end=Wide(e.offset)+e.size;
            first+=e.count;
        }
        if(first!=names)return false;
        for(U i=0;i<names;++i){
            const auto* name=checked.keys+64ull*i;
            if(std::memcmp(name,"@rgba/",6) || name[63])return false;
            if(mips){
                const auto* key=checked.mipKeys+64ull*i;
                if(*key && (std::memcmp(key,"@mip/",5) || key[63]))return false;
            }
        }
        *this=checked;
        return true;
    }
    bool find(U offset,Entry& result) const {
        U lo=0,hi=count;
        while(lo<hi){
            const U mid=lo+(hi-lo)/2;
            if(get(mid).offset>offset)hi=mid;
            else lo=mid+1;
        }
        if(!lo)return false;
        result=get(lo-1);
        return offset-result.offset<result.size;
    }
    const char* mip(const Entry& e,U i)const{
        if(!mipKeys || i>=e.count)return nullptr;
        const auto* key=mipKeys+64ull*(e.first+i);
        return *key?reinterpret_cast<const char*>(key):nullptr;
    }
    const char* texture(const Entry& e,U i) const {
        if(i>=e.count)return nullptr;
        return reinterpret_cast<const char*>(keys+64ull*(e.first+i));
    }
};
}
