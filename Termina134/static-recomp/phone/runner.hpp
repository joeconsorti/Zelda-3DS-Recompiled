// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "native.hpp"
#ifdef TERMINA_BOOT
#include "../port/emergency.hpp"
#include "../port/emergency_leaf.hpp"
#include "../port/thumb_recovery.hpp"
#include "../port/formatter.hpp"
#include <unordered_map>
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
    std::unordered_map<U,U> thumbCalls;
    void indexThumb(U raw,U translated){
        if(!(raw&1) || raw<base || raw>=0x61cfb4)return;
        U off=raw-1-base;
        if(off/4>=original.size())return;
        U op=original[off/4]>>((off&2)*8);
        if((op&0xff87)==0x4780)thumbCalls.emplace(translated,raw);
    }
    U rawCaller(U pc)const{
        auto it=thumbCalls.find(pc);
        return it==thumbCalls.end()?0:it->second;
    }
    void bindOriginal(std::span<const U> text){
        if(text.empty() || text.size()>offsets.size())throw std::invalid_argument("bad recovery extent");
        original=text;
        thumbCalls.clear();
    }
    void enableEmergency(port::Emergency& state,std::span<const U> text){
        bindOriginal(text);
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
            const U target=(status==bad_target||status==branch_request)?c->missing_target:c->fault_pc;
            const U site=c->fault_pc,lr=c->r[14];
            auto log=[&](U kind,U n,Status result){
                if(rescue)rescue->log.record(kind,target,site,lr,n,result,original,base);
                return result;
            };
            // A statically bound native callback for the older Rev 1
            // translation tables. This never enters the interpreter.
            if(status==branch_request && c->missing_target==port::wideReader){
                if(c->remaining>before ||
                   !port::thumbCaller(*c,original,offsets,rawCaller(site),port::wideReader) ||
                   !port::nativeWideRead(*c,original))
                    return log(port::FallbackLog::Formatter,0,bad_target);
                elapsed+=before-c->remaining+5;
                c->remaining=c->remaining>5?c->remaining-5:0;
                pc=c->fault_pc;
                if(!c->remaining)return timeslice;
                continue;
            }
            if(!rescue || c->remaining>before)return status;
            elapsed+=before-c->remaining;
            if((status!=unsupported && status!=bad_target) || !c->scheduled ||
               !c->remaining || c->remaining>>63)return status;
            if(status==bad_target && (c->missing_target&1)){
                if(++leafCalls>port::RecoveryLimits::maxCalls || !rescue->allowCall(elapsed) ||
                   !port::thumbCaller(*c,original,offsets,rawCaller(site),target))
                    return log(port::FallbackLog::Thumb,0,bad_target);
                U n=port::thumbLeaf(*c,original,offsets,base);
                log(port::FallbackLog::Thumb,n,n?ok:status);
                if(!n)return status;
                rescue->recordCall(elapsed,n);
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
