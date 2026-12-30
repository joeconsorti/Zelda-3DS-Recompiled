// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "memory.hpp"
#include <algorithm>
#include <iterator>
#include <map>
#include <vector>

namespace saria::port {
// Game-owned expandable heaps include the scene, sound and graphics storage.
// Manage ranges in C++ and mirror the observable block and list headers for
// code that walks an allocation list or reads a size at payload - 12.
class GameHeaps {
    struct Block { U start,end,prev,next; };
    struct Heap {
        U control,first,end,flags,head{},tail{};
        std::map<U,U> available{};    // inclusive header address -> exclusive end
        std::map<U,Block> used{};    // payload address -> owned interval
        void syncFree(Memory& ram,std::map<U,U>::iterator it){
            auto after=std::next(it);
            U prev=it==available.begin()?0:std::prev(it)->first;
            U next=after==available.end()?0:after->first;
            ram.put(it->first,0x4652);
            ram.put(it->first+4,it->second-it->first-16);
            ram.put(it->first+8,prev);
            ram.put(it->first+12,next);
            ram.put(prev?prev+12:control+0x24,it->first);
            ram.put(next?next+8:control+0x28,it->first);
        }
        void insert(Memory& ram,U a,U b){
            auto it=available.lower_bound(a);
            if(it!=available.end() && it->first==b){
                b=it->second;
                it=available.erase(it);
            }
            if(it!=available.begin() && std::prev(it)->second==a){
                auto before=std::prev(it);
                before->second=b;
                syncFree(ram,before);
            }else syncFree(ram,available.emplace_hint(it,a,b));
        }
        void remove(Memory& ram,std::map<U,U>::iterator it){
            U prev=it==available.begin()?0:std::prev(it)->first;
            auto after=available.erase(it);
            U next=after==available.end()?0:after->first;
            ram.put(prev?prev+12:control+0x24,next);
            ram.put(next?next+8:control+0x28,prev);
        }
        U allocate(Memory& ram,U bytes,U alignment,U group,bool bestFit,bool split,U phase=0){
            const bool back=bool(alignment>>31);
            const U align=back?0u-alignment:alignment;
            if(!align || (align&(align-1)) || bytes>end-first ||
               phase>=align || (phase&3) || (back && phase))return 0;
            const U size=(std::max(bytes,1u)+3)&~3u;
            auto choice=available.end();
            U result=0,smallest=~0u;
            auto fit=[&](auto it){
                const U begin=it->first+16,limit=it->second;
                const U space=limit-begin;
                if(size>space || space>=smallest)return false;
                // File-backed data may start partway through a native page.
                const U p=back?(limit-size)&-align:begin+((phase-begin)&(align-1));
                if(p<begin || p>limit-size)return false;
                result=p;
                smallest=space;
                choice=it;
                return !bestFit || size==space;
            };
            if(back){
                for(auto it=available.rbegin();it!=available.rend();++it)
                    if(fit(std::prev(it.base())))break;
            }else{
                for(auto it=available.begin();it!=available.end();++it)if(fit(it))break;
            }
            if(!result)return 0;
            U a=choice->first,b=choice->second,header=result-16;
            remove(ram,choice);
            // Keep room for the 16-byte header plus one word. The low
            // padding field has seven bits, including for large alignments.
            if(header-a>=20 && (back || split || header-a>127)){
                insert(ram,a,header);
                a=header;
            }
            if(b-result-size>=20 && (!back || split)){
                insert(ram,result+size,b);
                b=result+size;
            }
            if(flags&1)ram.clearAllocation(a,b-a);
            used.emplace(result,Block{a,b,tail,0});
            ram.put(header,0x5544|((group&255)<<16)|((header-a)<<24)|(U(back)<<31));
            ram.put(header+4,b-result);
            ram.put(header+8,tail);
            ram.put(header+12,0);
            if(tail){
                used.find(tail+16)->second.next=header;
                ram.put(tail+12,header);
            }else{
                head=header;
                ram.put(control+0x2c,head);
            }
            tail=header;
            ram.put(control+0x30,tail);
            return result;
        }
        bool release(Memory& ram,U p){
            auto it=used.find(p);
            if(it==used.end())return false;
            const auto [a,b,prev,next]=it->second;
            used.erase(it);
            if(prev)used.find(prev+16)->second.next=next;
            else head=next;
            if(next)used.find(next+16)->second.prev=prev;
            else tail=prev;
            ram.put(prev?prev+12:control+0x2c,next);
            ram.put(next?next+8:control+0x30,prev);
            insert(ram,a,b);
            ram.releasePayload(a+16,b-a-16);
            return true;
        }
    };
    std::map<U,Heap> heaps;
    std::vector<U> order;
    static constexpr U root=0x5bdafc;
    void link(Memory& ram){
        // Preserve registration order. A nested heap belongs to the smallest
        // containing range, and the root holds the unparented heaps.
        auto init=[&](U list){
            ram.put(list,0);ram.put(list+4,0);ram.put(list+8,4u<<16);
        };
        init(root);
        for(U id:order)init(id+12);
        for(U id:order){
            U list=root,range=~0u;
            for(const auto& [owner,h]:heaps){
                if(id==owner || id<h.first || id>=h.end || h.end-h.first>=range)continue;
                list=owner+12;
                range=h.end-h.first;
            }
            const U previous=ram.get(list+4);
            ram.put(id+4,previous);ram.put(id+8,0);
            ram.put(previous?previous+8:list,id);
            ram.put(list+4,id);ram.put(list+8,ram.get(list+8)+1);
        }
    }
public:
    U open(Memory& ram,U id,U address,U length,U flags){
        if(!ram.at(id,0x3c) || !ram.at(address,length))return 0;
        U a=(address+3)&~3u,b=(address+length)&~3u;
        if(a+20>b)return 0;
        if(!heaps.contains(id))order.push_back(id);
        auto& h=heaps.insert_or_assign(id,Heap{id,a,b,flags&255}).first->second;
        ram.put(id,0x45585048);
        ram.put(id+0x18,a);ram.put(id+0x1c,b);ram.put(id+0x20,flags&255);
        ram.put(id+0x2c,0);ram.put(id+0x30,0);ram.put(id+0x34,0);
        *ram.at(0x55a164,1)=1;
        h.insert(ram,a,b);
        link(ram);
        return id;
    }
    U extent(U id,U& first)const{
        auto it=heaps.find(id);
        if(it==heaps.end())return 0;
        first=it->second.first;
        return it->second.end-first;
    }
    void close(Memory& ram,U id){
        if(!heaps.erase(id))return;
        std::erase(order,id);
        ram.put(id+4,0);ram.put(id+8,0);
        link(ram);
    }
    U payload(U owner,U address)const{
        auto it=heaps.find(owner+0x18);
        if(it==heaps.end())return 0;
        const auto& blocks=it->second.used;
        auto block=blocks.find(address);
        return block==blocks.end()?0:block->second.end-address;
    }
    void trim(Memory& ram)const{
        for(const auto& [_,heap]:heaps)
            for(const auto& [header,end]:heap.available)
                ram.reclaim(header+16,end-header-16);
    }
    void discard(Memory& ram,U start,U end,bool shrinking=true){
        // Freeing a payload can retire children without retiring its parent.
        // Shrinking the backing mapping also invalidates partial overlaps.
        auto count=std::erase_if(order,[&](U id){
            auto it=heaps.find(id);
            const auto& h=it->second;
            const bool storage=shrinking?(h.first<end && h.end>start):
                                         (h.first>=start && h.end<=end);
            if(!storage && !(id<end && id+0x3c>start))return false;
            heaps.erase(it);
            ram.put(id+4,0);ram.put(id+8,0);
            return true;
        });
        if(count)link(ram);
    }
    bool allocate(Memory& ram,U owner,U size,U align,U group,U best,U split,U& result,U phase=0){
        auto it=heaps.find(owner+0x18);
        if(it==heaps.end())return false;
        auto& h=it->second;
        ram.put(h.control+0x34,(group&65535)|(best<<16));
        *ram.at(h.control+0x38,1)=uint8_t(split);
        result=h.allocate(ram,size,align,group,best,split,phase);
        return ram.put(owner+0x54,U(h.used.size()));
    }
    bool release(Memory& ram,U owner,U p,U& count,U* bytes=nullptr){
        auto it=heaps.find(owner+0x18);
        if(it==heaps.end())return false;
        auto block=it->second.used.find(p);
        if(block==it->second.used.end())return false;
        if(bytes)*bytes=block->second.end-p;
        if(!it->second.release(ram,p))return false;
        count=U(it->second.used.size());
        return ram.put(owner+0x54,count);
    }
};
}
