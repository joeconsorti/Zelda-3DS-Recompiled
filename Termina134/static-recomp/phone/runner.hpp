// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "native.hpp"
#ifdef TERMINA_BOOT
#include "../port/emergency.hpp"
#include "../port/emergency_leaf.hpp"
#include "../port/thumb_recovery.hpp"
#include <cstdio>
#endif
#include <stdexcept>
#include <sys/mman.h>
namespace saria::phone {
// Accept only compiler-owned output or the exact pinned revision digest.
struct Executable {
    void* memory;
    size_t bytes;
    std::span<const U> offsets;
#ifdef TERMINA_BOOT
    // Only the verified original ARM text is eligible. Never compile from
    // writable guest RAM or the extra ARM translation of Thumb routines.
    std::span<const U> original{};
    port::Emergency* rescue{};
    mutable Wide elapsed{};
    void enableEmergency(port::Emergency& state,std::span<const U> text){
        if(text.empty() || text.size()>offsets.size())throw std::invalid_argument("bad recovery extent");
        original=text;
        rescue=&state;
    }
#endif
    Executable(std::span<const U> table,std::span<const U> words):
        bytes(words.size_bytes()),offsets(table) {
        if(!bytes||table.empty())throw std::runtime_error("Empty native module");
        for(U off:table) if(off!=~0u&&((off&3)||off>=bytes))throw std::runtime_error("Bad offset");
        memory=mmap(nullptr,bytes,PROT_READ|PROT_WRITE,MAP_ANONYMOUS|MAP_PRIVATE,-1,0);
        if(memory==MAP_FAILED)throw std::runtime_error("Native allocation failed");
        std::memcpy(memory,words.data(),bytes);
        auto p=static_cast<char*>(memory);
        __builtin___clear_cache(p,p+bytes);
        if(mprotect(memory,bytes,PROT_READ|PROT_EXEC)!=0) {
            munmap(memory,bytes);
            throw std::runtime_error("Device denied executable mapping");
        }
    }
    Executable(const Executable&)=delete;
    ~Executable(){munmap(memory,bytes);}
    Status run(Context* c,U pc) const {
        if(!c||(!c->ram&&!c->access)||Wide(c->base)+c->size>(1ull<<32))return invalid_input;
        [[maybe_unused]] U leafCalls=0;
        for(;;){
            c->fault_pc=c->missing_target=0;
#ifdef TERMINA_BOOT
            const Wide before=c->remaining;
#endif
            const Status status=phone_enter(c,offsets.data(),static_cast<const U*>(memory),U(offsets.size()),pc);
#ifdef TERMINA_BOOT
            const U target=status==bad_target?c->missing_target:c->fault_pc;
            const U site=c->fault_pc,lr=c->r[14];
            auto log=[&](U kind,U n,Status result){
                if(rescue)rescue->log.record(kind,target,site,lr,n,result,original,base);
                return result;
            };
            // Rev 1 wide formatter. Older prepared dispatch tables omitted
            // the indirect Thumb read16 callback produced by 10040c..100412.
            // Limit the repair to this particular body and its ABI.
            if(status==bad_target && c->missing_target==0x1003f9 && c->scheduled &&
               c->remaining<=before && c->r[14]>=0x622e98 &&
               c->r[14]<0x623300 && c->r[0]==c->r[4]){
                U st=c->r[0],callback=0,cursor=0,ch=0;
                if(st>0xffffffebu || !transfer(*c,st+12,callback,4,true) || callback!=0x1003f9 ||
                   !transfer(*c,st+16,cursor,4,true) || !transfer(*c,cursor,ch,2,true))return log(port::FallbackLog::Formatter,0,status);
                U next=cursor+2;
                if(!transfer(*c,st+16,next,4,false))return log(port::FallbackLog::Formatter,0,bad_memory);
                log(port::FallbackLog::Formatter,5,ok);
                if(rescue)rescue->slots.fetch_add(5,std::memory_order_relaxed);
                c->r[1]=cursor;c->r[2]=next;c->r[0]=ch;
                c->flags=(next&0x80000000u)|(!next?0x40000000u:0)|
                    (next<cursor?0x20000000u:0)|((~cursor&next&0x80000000u)>>3);
                elapsed+=before-c->remaining+5;c->remaining=c->remaining>5?c->remaining-5:0;
                pc=c->r[14];c->missing_target=0;
                if(!c->remaining){c->fault_pc=pc;return timeslice;}
                continue;
            }
            if(!rescue || c->remaining>before)return status;
            elapsed+=before-c->remaining;
            if((status!=unsupported && status!=bad_target) || !c->scheduled ||
               !c->remaining || c->remaining>>63)return status;
            if(status==bad_target && (c->missing_target&1)){
                if(++leafCalls>128)return log(port::FallbackLog::Thumb,0,limit);
                U n=port::thumbLeaf(*c,original,offsets,base);
                log(port::FallbackLog::Thumb,n,n?ok:status);
                if(!n)return status;
                rescue->recent[rescue->recoveries%4]=elapsed;++rescue->recoveries;rescue->slots.fetch_add(n,std::memory_order_relaxed);
                elapsed+=n;c->remaining-=n;pc=c->fault_pc;
                if(!c->remaining)return timeslice;
                continue;
            }
            const U count=port::recoverLeaf(*rescue,*c,status,elapsed,c->remaining,base,
                offsets.first(original.size()),[&](U off,U& word){
                    const U addr=base+off;
                    if(c->thumb_pages && addr<0x1000000){
                        const auto page=c->thumb_pages[addr>>12];
                        const U index=(addr>>1)&2047;
                        if(page && (page[index] || page[index+1]))return false;
                    }
                    word=original[off/4];
                    return true;
                },true);
            log(port::FallbackLog::Arm,count,count?ok:status);
            if(!count)return status;
            c->remaining-=count;
            c->svc=0;
            elapsed+=count;
            pc=c->fault_pc;
            std::fprintf(stderr,"Emergency JIT pc=%08x slots=%u resume=%08x\n",pc-4*count,count,pc);
            if(!c->remaining)return timeslice;
#else
            return status;
#endif
        }
    }
};
}
