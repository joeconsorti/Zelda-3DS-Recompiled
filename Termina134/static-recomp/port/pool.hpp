// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "memory.hpp"
#include <map>
#include <iterator>
#include <algorithm>

namespace saria::port {
// Native owner for the two asset heaps. The title can inspect the in-band
// 16-byte headers. Keep them in sync, but never follow links read from a
// loaded file. All mutations run on the owning game thread.
class AssetPool {
    struct Block { U size; bool free; };
    using Blocks=std::map<U,Block>;
    Blocks blocks;
    U owner{},first{},length{},guard{};
    static constexpr U header=16;
    void write(Memory& memory,Blocks::iterator it){
        auto next=std::next(it);
        U at=it->first;
        memory.put(at,0x7373|(it->second.free?0x10000:0));
        memory.put(at+4,it->second.size);
        memory.put(at+8,next==blocks.end()?0:next->first);
        memory.put(at+12,it==blocks.begin()?0:std::prev(it)->first);
    }
    // Split one free span without changing the order of any other block.
    Blocks::iterator split(Memory& memory,Blocks::iterator low,U bytes){
        U at=low->first+header+bytes;
        auto high=blocks.emplace_hint(std::next(low),at,Block{low->second.size-bytes-header,true});
        low->second.size=bytes;
        write(memory,low);
        write(memory,high);
        auto after=std::next(high);
        if(after!=blocks.end())memory.put(after->first+12,at);
        return high;
    }
    bool live(const Memory& memory)const{
        return owner && !blocks.empty() && memory.at(first,length);
    }
public:
    U lockAddress()const{return guard;}
    bool open(Memory& memory,U control,U address,U capacity,U lock=0){
        auto* record=memory.at(control,15);
        if(!record)return false;
        U padding=(-address)&15;
        if(address && (capacity<padding || !memory.at(address,capacity)))return false;
        blocks.clear();
        first=length=0;
        owner=control;
        std::memset(record,0,15);
        if(address && capacity-padding>=2*header){
            first=address+padding;
            length=(capacity-padding)&~15u;
            auto it=blocks.emplace(first,Block{length-header,true}).first;
            write(memory,it);
            memory.put(owner,first);
            memory.put(owner+4,address);
        }
        guard=lock;
        memory.put(owner+8,guard);
        record[13]=1;
        return true;
    }
    void close(Memory& memory){
        if(auto* record=memory.at(owner,15))std::memset(record,0,15);
        owner=first=length=guard=0;
        blocks.clear();
    }
    U discard(Memory& memory,U start,U end,bool shrinking=true){
        if(!owner)return 0;
        const bool storage=length && (shrinking?(first<end && first+length>start):
                                                 (first>=start && first+length<=end));
        const bool lock=guard && guard<end && guard+12>start;
        const bool control=owner<end && owner+15>start;
        if(!storage && !lock && !control)return 0;
        // Detach before releasing a separate guard. Its default allocator
        // will recursively retire that payload as well.
        const U release=lock?0:guard;
        close(memory);
        return release;
    }
    U allocate(Memory& memory,U bytes,bool rear,U page=0,U phase=0){
        if(!live(memory) || bytes>length-header)return 0;
        const U size=(bytes+15)&~15u;
        auto fits=[size](const auto& pair){return pair.second.free && pair.second.size>=size;};
        auto it=blocks.end();
        if(rear){
            auto rev=std::find_if(blocks.rbegin(),blocks.rend(),fits);
            if(rev!=blocks.rend())it=std::prev(rev.base());
        }else it=std::find_if(blocks.begin(),blocks.end(),fits);
        if(it==blocks.end())return 0;
        // Preserve first/last fit and the 16-byte ABI. When possible,
        // align this file's payload within the selected block so the APK
        // and destination have the same page offset. Both remaining gaps
        // are usable by the pool. A tight block keeps the usual placement.
        const U room=it->second.size-size;
        U skip=rear && room>header?room:0;
        if(page && !(page&(page-1)) && phase<page && !(phase&15)){
            const U start=it->first+header;
            if(rear){
                U delta=(start+room-phase)&(page-1);
                if(delta<=room && (room==delta || room-delta>header))skip=room-delta;
            }else{
                U delta=(phase-start)&(page-1);
                if(delta && delta<=header)delta+=page;
                if(delta<=room)skip=delta;
            }
        }
        if(skip)it=split(memory,it,skip-header);
        if(it->second.size>size+header)split(memory,it,size);
        it->second.free=false;
        write(memory,it);
        return it->first+header;
    }
    void trim(Memory& memory)const{
        if(!live(memory))return;
        for(const auto& [at,block]:blocks)
            if(block.free)memory.reclaim(at+header,block.size);
    }
    U start()const{return first;}
    U capacity()const{return length;}
    U payload(const Memory& memory,U address)const{
        if(!address || !live(memory))return 0;
        auto it=blocks.find(address-header);
        return it==blocks.end() || it->second.free?0:it->second.size;
    }
    U release(Memory& memory,U address){
        if(!address || !live(memory))return 0;
        auto it=blocks.find(address-header);
        if(it==blocks.end() || it->second.free)return 0;
        const U bytes=it->second.size;
        it->second.free=true;
        auto next=std::next(it);
        if(next!=blocks.end() && next->second.free){
            it->second.size+=header+next->second.size;
            blocks.erase(next);
        }
        if(it!=blocks.begin() && std::prev(it)->second.free){
            auto left=std::prev(it);
            left->second.size+=header+it->second.size;
            blocks.erase(it);
            it=left;
        }
        write(memory,it);
        next=std::next(it);
        if(next!=blocks.end())memory.put(next->first+12,it->first);
        memory.releasePayload(address,bytes);
        return bytes;
    }
    bool usage(Memory& memory,U largest,U available,U used)const{
        if(!memory.at(largest,4) || !memory.at(available,4) || !memory.at(used,4))return false;
        U maxFree=0,freeBytes=0,usedBytes=0;
        for(const auto& [_,block]:blocks){
            if(block.free){
                maxFree=std::max(maxFree,block.size);
                freeBytes+=block.size;
            }else usedBytes+=block.size;
        }
        return memory.put(largest,maxFree) && memory.put(available,freeBytes) && memory.put(used,usedBytes);
    }
};
}
