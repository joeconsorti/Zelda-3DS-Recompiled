// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "performance.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <mutex>
#include <sys/resource.h>

namespace saria::port::diag {
using Word=uint32_t;
inline uint64_t now(){return perfMicros(CLOCK_MONOTONIC);}
struct Timer {
    Word& sum;
    uint64_t start=now();
    ~Timer(){sum+=Word(now()-start);}
};
// Each producer has its own buffer. Preserve the cold start even if the
// player takes several minutes to open the document picker.
template<size_t Columns,size_t Capacity,size_t Keep>
class History {
    static_assert(Keep<Capacity);
    using Row=std::array<Word,Columns>;
    std::unique_ptr<Row[]> rows{new Row[Capacity]};
    uint64_t count{};
    std::mutex lock;
public:
    void push(Row row){
        std::lock_guard guard(lock);
        rows[count<Keep?count:Keep+(count-Keep)%(Capacity-Keep)]=row;
        ++count;
    }
    static constexpr size_t bytes=16+Capacity*sizeof(Row);
    void copy(unsigned char*& out){
        std::lock_guard guard(lock);
        const Word n=std::min<uint64_t>(count,Capacity);
        const Word header[]={Columns,n,Word(count-n),Keep};
        std::memcpy(out,header,16);out+=16;
        auto write=[&](size_t i,size_t size){
            if(size){std::memcpy(out,&rows[i],size*sizeof(Row));out+=size*sizeof(Row);}
        };
        if(count<=Capacity){write(0,n);return;}
        auto first=Keep+(count-Keep)%(Capacity-Keep);
        write(0,Keep);write(first,Capacity-first);write(Keep,first-Keep);
    }
};
// Per-thread cumulative counters distinguish mapped assets needing I/O
// from first touches of resident memory and involuntary CPU preemption.
struct Faults {
    Word minor=~0u,major=~0u,preempt=~0u;
    Faults(){
        rusage r{};
        if(!getrusage(RUSAGE_THREAD,&r)){
            minor=Word(r.ru_minflt);major=Word(r.ru_majflt);preempt=Word(r.ru_nivcsw);
        }
    }
};
struct Stages {
    Word pipeline{},created{},firstPipeline{},terrain{},fence{},upload{},acquire{},submit{},present{};
    void add(Word id){if(!created++)firstPipeline=id;}
};
struct Trace {
    const uint64_t origin=now();
    History<28,8192,2400> games;
    History<34,24576,7200> renders;
    History<197,4096,0> fog;
    History<7,16384,4096> cues;
    std::atomic<Word> triggers{};
    Word previousWings{},request{},sound{},geometry{},fairy{},dash{},sequence{};
    uint64_t previous{},lastCpu{};
    Word stamp()const{return Word(now()-origin);}
    void event(Word tick,Word kind,Word id,Word slot,Word detail=0,Word source=0){
        cues.push({stamp(),tick,kind,id&0xffffff,slot,detail,source});
    }
    void requested(Word tick,Word id,bool isFairy){
        const bool bell=id==0x10003f5;
        dash+=bell;fairy+=isFairy;
        if(bell || isFairy)triggers.fetch_or(bell?1:2,std::memory_order_relaxed);
        event(tick,0,id,~0u);
    }
    static constexpr size_t bytes=8+decltype(games)::bytes+decltype(renders)::bytes+decltype(cues)::bytes+decltype(fog)::bytes;
    int snapshot(unsigned char* dst,size_t size){
        if(!dst || size<bytes)return 0;
        auto out=dst;
        std::memcpy(out,&origin,8);out+=8;
        games.copy(out);renders.copy(out);cues.copy(out);fog.copy(out);
        return int(out-dst);
    }
};
}
