// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "memory.hpp"
#include <iterator>
#include <map>

namespace saria::port {
// Regions describe sub-allocations inside an existing arena, such as the
// startup stack and work buffers. The game reads a circular list ordered by
// decreasing address, with its minimum-address member at control + 8.
class Reservations {
    struct Span { U owner,length; };
    struct Region {
        U first{},limit{};
        std::map<U,Span> spans{};
    };
    std::map<U,Region> regions;
public:
    bool open(Memory& ram,U control,U first,U bytes){
        if(!ram.at(control,24) || !first || Wide(first)+bytes>0x20000000)return false;
        regions.insert_or_assign(control,Region{first,first+bytes});
        ram.put(control,first);
        ram.put(control+4,first+bytes);
        ram.put(control+8,0);
        ram.put(control+12,1);
        ram.put(control+16,0);
        ram.put(control+20,0);
        return true;
    }
    // Only the application arena changes extent. A partial shrink must
    // leave all live reservations intact. Complete teardown retires every
    // header, including the descriptor for the default allocator.
    bool resize(Memory& ram,U control,U bytes){
        auto found=regions.find(control);
        if(found==regions.end())return true;
        auto& region=found->second;
        if(!bytes){
            for(const auto& [_,span]:region.spans)
                if(auto* record=ram.at(span.owner,16))std::memset(record,0,16);
            regions.erase(found);
            if(auto* record=ram.at(control,24))std::memset(record,0,24);
            return true;
        }
        const Wide limit=Wide(region.first)+bytes;
        if(limit>0x20000000)return false;
        if(!region.spans.empty()){
            const auto& last=*region.spans.rbegin();
            if(Wide(last.first)+last.second.length>limit)return false;
        }
        region.limit=U(limit);
        return ram.put(control+4,region.limit);
    }
    U reserve(Memory& ram,U control,U owner,U length,U guard){
        auto found=regions.find(control);
        if(found==regions.end() || !ram.at(owner,16) || !length)return 0;
        auto& region=found->second;
        auto& spans=region.spans;
        for(const auto& [_,span]:spans)if(span.owner==owner)return 0;
        U upper=region.limit,at=0;
        for(auto it=spans.rbegin();it!=spans.rend();++it){
            const Wide start=Wide(it->first)+it->second.length+guard;
            if(start+length<=upper){at=U(start);break;}
            upper=it->first>=guard?it->first-guard:0;
        }
        if(!at && Wide(region.first)+length<=upper)at=region.first;
        if(!at)return 0;
        auto [it,inserted]=spans.emplace(at,Span{owner,length});
        if(!inserted)return 0;
        auto high=std::next(it);
        const U prev=(high==spans.end()?spans.begin():high)->second.owner;
        const U next=(it==spans.begin()?spans.rbegin()->second:std::prev(it)->second).owner;
        ram.put(owner,next);ram.put(owner+4,prev);
        ram.put(owner+8,at);ram.put(owner+12,length);
        ram.put(prev,owner);ram.put(next+4,owner);
        ram.put(control+8,spans.begin()->second.owner);
        return at;
    }
    bool release(Memory& ram,U control,U owner,U* address=nullptr,U* length=nullptr){
        auto found=regions.find(control);
        if(found==regions.end() || !ram.at(owner,16))return false;
        auto& spans=found->second.spans;
        auto it=spans.find(ram.get(owner+8));
        if(it==spans.end() || it->second.owner!=owner)return false;
        if(spans.size()>1){
            auto high=std::next(it);
            const U prev=(high==spans.end()?spans.begin():high)->second.owner;
            const U next=(it==spans.begin()?spans.rbegin()->second:std::prev(it)->second).owner;
            ram.put(prev,next);ram.put(next+4,prev);
        }
        if(address)*address=it->first;
        if(length)*length=it->second.length;
        spans.erase(it);
        ram.put(control+8,spans.empty()?0:spans.begin()->second.owner);
        std::memset(ram.at(owner,16),0,16);
        return true;
    }
};
}
