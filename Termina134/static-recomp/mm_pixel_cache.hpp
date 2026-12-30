// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/pixels.hpp"
#include <cstring>
#include <list>
#include <vector>

namespace saria::port {
// Owned by the game thread. Source addresses can be recycled mid-scene,
// so matching a descriptor is insufficient. Validate every encoded byte.
class MmPixelCache {
    struct Entry {
        U ptr,w,h,format;
        std::vector<unsigned char> encoded;
        std::vector<U> rgba;
        size_t bytes()const{return encoded.size()+sizeof(U)*rgba.size();}
    };
    std::list<Entry> recent;
    size_t used{};
    static constexpr size_t limit=8*1024*1024;
public:
    void clear(){recent.clear();used=0;}
    // The same validated source extent is used for decoding and comparison.
    bool expand(U ptr,const unsigned char* src,U w,U h,U fmt,U* dst){
        const size_t bytes=textureBytes(w,h,fmt);
        if(!bytes)return false;
        const size_t pixels=size_t(w)*h;
        for(auto it=recent.begin();it!=recent.end();++it){
            if(it->ptr!=ptr||it->w!=w||it->h!=h||it->format!=fmt)continue;
            if(std::memcmp(it->encoded.data(),src,bytes)==0){
                std::memcpy(dst,it->rgba.data(),pixels*sizeof(U));
                recent.splice(recent.begin(),recent,it);
                return true;
            }
            used-=it->bytes();
            recent.erase(it);
            break;
        }
        expandPixels(src,w,h,fmt,reinterpret_cast<unsigned char*>(dst));
        const size_t cost=bytes+pixels*sizeof(U);
        if(cost>limit || pixels<256)return false;
        while(used+cost>limit || recent.size()>=96){
            used-=recent.back().bytes(); recent.pop_back();
        }
        recent.push_front({ptr,w,h,fmt,{src,src+bytes},{dst,dst+pixels}});
        used+=cost;
        return false;
    }
};
}
