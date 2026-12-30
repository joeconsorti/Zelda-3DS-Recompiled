// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "frame.hpp"
#include <algorithm>
#include <unordered_map>

namespace saria::port {
// UI materials refer to writable image addresses. Keep a byte-for-byte
// snapshot across frames so address reuse and changes to glyphs are visible.
// Immutable pack hits need only their offset. Generated images also retain
// their decoded pixels, since the transient frame buffer is reset each frame.
class UiImages {
    struct Entry {
        U width{},height{},format{},packed{};
        Wide access{};
        std::vector<unsigned char> original;
        std::shared_ptr<const Atlas> decoded;
        size_t bytes()const{return original.size()+(decoded?decoded->size()*4:0);}
    };
    std::unordered_map<U,Entry> entries;
    Wide clock{};
    size_t used{};
public:
    int fontMode{};
    static constexpr size_t capacity=8*1024*1024,maxEntries=256;
#ifndef __ANDROID__
    Wide hits{},misses{},skippedHashBytes{},hashedBytes{},skippedPixels{};
#endif
    size_t bytes()const{return used;}
    void clear(){
        entries.clear();
        used=0;
    }
    void discard(U address,U end){
        std::erase_if(entries,[&](const auto& item){
            if(item.first>=end || Wide(item.first)+item.second.original.size()<=address)return false;
            used-=item.second.bytes();
            return true;
        });
    }
    size_t size()const{return entries.size();}
    bool current(const Frame& frame,const Frame::Image& image,const unsigned char* source,U length)const{
        const auto found=entries.find(image.source);
        if(found==entries.end())return false;
        const auto& e=found->second;
        if(e.width!=image.width || e.height!=image.height || e.format!=image.format ||
           e.original.size()!=length || std::memcmp(source,e.original.data(),length))return false;
        if(e.packed)return e.packed==image.offset;
        const U index=image.offset&~atlasTexture;
        return (image.offset&atlasTexture) && index<frame.atlases.size() && e.decoded==frame.atlases[index];
    }
    bool restore(Frame& frame,U address,const unsigned char* source,U length,U format,Draw::Constants& p){
        const auto found=entries.find(address);
        if(found==entries.end())return false;
        auto& e=found->second;
        if(e.width!=p.width || e.height!=p.height || e.format!=format ||
           e.original.size()!=length || std::memcmp(source,e.original.data(),length))return false;
        if(e.packed)p.texel=e.packed;
        else {
            const U scaled=U(e.decoded->size())/(e.width*e.height);
            const U scale=scaled==16?4:scaled==4?2:1;
            if(scale>1 && !frame.canScaleText(e.decoded->size()))return false;
            if(!frame.attach(e.decoded,p.width*scale,p.height*scale,p.texel))return false;
        }
        e.access=++clock;
#ifndef __ANDROID__
        ++hits;
        skippedHashBytes+=length;
        if(e.decoded)skippedPixels+=e.decoded->size();
#endif
        return true;
    }
    void remember(const Frame& frame,U address,const unsigned char* source,U length,U format,
                  const Draw::Constants& p){
#ifndef __ANDROID__
        ++misses;
        hashedBytes+=length;
#endif
        const U packed=(p.texel&preparedTexture)?p.texel:0;
        const size_t pixels=packed?0:frame.atlases[p.texel&~atlasTexture]->size();
        const size_t cost=length+pixels*4;
        const size_t limit=fontMode?3*capacity:capacity;
        if(cost>limit)return;
        auto old=entries.find(address);
        if(old!=entries.end()){
            used-=old->second.bytes();
            // Reuse allocations when a mutable image is redrawn in place.
            if(old->second.original.size()!=length || old->second.bytes()!=cost){
                entries.erase(old);
                old=entries.end();
            }else old->second.access=++clock;
        }
        while(used+cost>limit || (old==entries.end() && entries.size()>=maxEntries)){
            auto oldest=std::min_element(entries.begin(),entries.end(),[](const auto& a,const auto& b){
                return a.second.access<b.second.access;
            });
            used-=oldest->second.bytes();
            entries.erase(oldest);
        }
        auto& e=entries[address];
        e.access=++clock;
        e.width=p.width;e.height=p.height;e.format=format;e.packed=packed;
        e.original.assign(source,source+length);
        if(pixels)e.decoded=frame.atlases[p.texel&~atlasTexture];
        else e.decoded.reset();
        used+=cost;
    }
};
}
