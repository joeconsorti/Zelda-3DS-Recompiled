// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace saria::port {
// Writers publish immutable keys once. Snapshot readers never access game RAM.
// The table is never recycled while a session exists. No waiting or I/O on emit.
struct RenderJournal {
    using Word=uint32_t;
    enum Kind : Word { Draw, Material, Texture, Particle, Recovery, Overflow };
    struct Slot {
        std::atomic<Word> state{},hits{},last{};
        Word scene,room,pc,resource,detail,first;
        Kind kind;
        int status;
        char reason[56];
    };
    static constexpr Word capacity=256, unknown=~0u;
    Slot slots[capacity]{};
    std::atomic<Word> lost{},revision{};
    void add(Kind kind,const char* why,Word frame,Word scene=unknown,Word room=unknown,
             Word pc=0,Word resource=0,Word detail=0,int status=0){
        if(!why)why="unspecified";
        Word h=Word(kind)*31+scene+room*73+pc*43+resource*37+detail+Word(status);
        h^=h>>16;h*=2654435761u;
        for(Word i=0;i<12;++i){
            Slot& s=slots[((h>>24)+i)&(capacity-1)];
            Word state=s.state.load(std::memory_order_acquire);
            if(!state && s.state.compare_exchange_strong(state,1)){
                s.first=frame;s.kind=kind;s.scene=scene;s.room=room;s.pc=pc;
                s.resource=resource;s.detail=detail;s.status=status;
                std::strncpy(s.reason,why,sizeof(s.reason)-1);
                s.state.store(2,std::memory_order_release);
            }else if(state!=2 || s.kind!=kind || s.scene!=scene || s.room!=room ||
                s.pc!=pc || s.resource!=resource || s.detail!=detail || s.status!=status ||
                std::strncmp(s.reason,why,sizeof(s.reason)-1))continue;
            s.last.store(frame,std::memory_order_relaxed);
            s.hits.fetch_add(1,std::memory_order_release);
            revision.fetch_add(1,std::memory_order_release);
            return;
        }
        lost.fetch_add(1,std::memory_order_relaxed);
        revision.fetch_add(1,std::memory_order_release);
    }
    std::string snapshot() const{
        std::string out;
        static constexpr const char* names[]={"draw","material","texture","particle","recovered"};
        char row[256];
        for(auto& s:slots){
            if(s.state.load(std::memory_order_acquire)!=2)continue;
            auto hits=s.hits.load(std::memory_order_acquire);
            if(!hits)continue;
            char label[sizeof(s.reason)];
            std::memcpy(label,s.reason,sizeof(label));
            for(auto& ch:label)if(ch && (ch<32 || ch>126 || ch==',' || ch=='"'))ch='_';
            std::snprintf(row,sizeof(row),"%s,%s,%u,%u,%d,%d,%08x,%08x,%08x,%d,%u\n",
                names[s.kind],label,s.first,s.last.load(),int(s.scene),int(s.room),s.pc,
                s.resource,s.detail,s.status,hits);
            out+=row;
        }
        if(auto n=lost.load()){
            std::snprintf(row,sizeof(row),"overflow,table full,0,0,-1,-1,0,0,0,0,%u\n",n);
            out+=row;
        }
        return out;
    }
};
// Only retry driver/compiler failures. Memory exhaustion, device loss and
// validation errors are left to the platform's existing recovery paths.
template<class Create,class Report>
inline auto createWithRecovery(Create create,Report report){
    auto result=create(false);
    if(!result)return result;
    report(false,result);
    if(int(result)!=-13 && int(result)!=-8 && int(result)!=1000297000)return result;
    auto retry=create(true);
    report(!retry,retry?retry:result);
    return retry;
}
}
