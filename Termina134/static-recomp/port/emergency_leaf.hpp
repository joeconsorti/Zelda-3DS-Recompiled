// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include <array>
#include <cstddef>
#include <span>
#ifdef _WIN32
#include "win_gap.hpp"
namespace saria::port {
#else
#include <sys/mman.h>
#include <unistd.h>

namespace saria::port {
// Leaf function ABI: x0 points to the register file. All memory offsets
// are fixed register indices. Neither branch destinations nor host code
// words are read from game RAM. No calls, stack, vector or x18 usage.
struct EmergencyLeaf {
    std::array<U,160> words{};
    U used{};
    bool emit(U op){
        if(used>=words.size())return false;
        words[used++]=op;
        return true;
    }
    bool load(U scratch,U source){
        return source<15 && emit(0xb9400000|(source<<10)|scratch);
    }
    bool store(U scratch,U dest){
        return dest<15 && emit(0xb9000000|(dest<<10)|scratch);
    }
    bool start(){
        return emit(0xd503245f) && emit(0xb9403c0c) && emit(0xd51b420c);
    }
    bool dual(U op){
        // MM3D also uses ARMv6 dual signed multiplies. Restore NZCV
        // after the sticky-Q calculation before the next conditional op.
        auto reg=[](U word,U shift){return (word>>shift)&15;};
        if((op&0xfff00090)!=0xe7000010 || reg(op,16)==15 ||
           reg(op,8)==15 || reg(op,0)==15 || words.size()-used<26)return false;
        constexpr U q=offsetof(Context,extra_flags);
        static_assert(q%4==0 && q<16384);
        auto& code=words;
        auto& i=used;
        code[i++]=0xb9400009|(reg(op,0)<<10);
        code[i++]=0xb940000a|(reg(op,8)<<10);
        if(op&32)code[i++]=0x138a414a; // exchange halfwords of second operand
        code[i++]=0x13003d2b;code[i++]=0x13003d4c; // sxth
        code[i++]=0x13107d29;code[i++]=0x13107d4a; // asr #16
        code[i++]=0x1b0c7d6b; // low product
        if(op&64)code[i++]=0x1b0aad2b; // SMUSD: low - high
        else{
            code[i++]=0x1b0a2d2b; // SMUAD: low + high
            // Only (-32768 * -32768) twice can overflow the signed sum.
            code[i++]=0x52b0000c;code[i++]=0x6b0c017f;code[i++]=0x54000081;
            code[i++]=0xb940000c|(q<<8);
            code[i++]=0x3205018c;
            code[i++]=0xb900000c|(q<<8);
        }
        if(reg(op,12)!=15){
            // SMLAD/SMLSD, including X variants. Read Ra before
            // writing Rd so aliases work. Either overflow sets Q.
            code[i++]=0xb940000cu|(reg(op,12)<<10);
            code[i++]=0x2b0c016b; // adds w11,w11,w12
            code[i++]=0x54000087; // b.vc +16
            code[i++]=0xb940000c|(q<<8);
            code[i++]=0x3205018c;
            code[i++]=0xb900000c|(q<<8);
        }
        code[i++]=0xb900000b|(reg(op,16)<<10);
        return emit(0xb9403c0c) && emit(0xd51b420c);
    }
    bool body(U op){
        const U n=(op>>16)&15,d=(op>>12)&15,m=op&15,s=(op>>8)&15;
        // ARMv6 PKHBT / PKHTB. A zero ASR field means shift by 32.
        if((op&0xff00030)==0x6800010){
            const bool top=op&64;
            U shift=(op>>7)&31;
            if(!load(9,n)||!load(10,m))return false;
            if(top){
                if(!shift)shift=31;
                if(!emit(0x13007d4a|(shift<<16)) || // asr w10,w10,#shift
                   !emit(0x33003d49))return false;    // bfxil w9,w10,#0,#16
            }else{
                if(shift && !emit(0x5300014a|((32-shift)<<16)|((31-shift)<<10)))return false;
                if(!emit(0x33003d2a))return false;    // bfxil w10,w9,#0,#16
            }
            return store(top?9:10,d);
        }
        // Signed high multiply, with optional rounding, SMMUL / SMMULR.
        if((op&0xff0f0d0)==0x750f010){
            return load(9,m) && load(10,s) && emit(0x9b2a7d29) && // smull x9,w9,w10
                (!(op&32) || (emit(0x52b0000a) && emit(0x8b0a0129))) &&
                emit(0xd360fd29) && store(9,n);
        }
        // Ordinary integer holes. Allow immediate and unshifted register
        // operands only. Never treat a PC write or system opcode as ALU.
        if(op>>26 || (!(op&(1u<<25)) && (op&0xff0)))return false;
        const U kind=(op>>21)&15;
        const bool set=op&(1u<<20);
        U alu=0;
        switch(kind){
        case 0: alu=0x0a000000;break; // AND
        case 1: alu=0x4a000000;break; // EOR
        case 2: case 10: alu=0x4b000000;break; // SUB / CMP
        case 4: case 11: alu=0x0b000000;break; // ADD / CMN
        case 12: case 13: alu=0x2a000000;break; // ORR / MOV
        case 14: alu=0x0a200000;break; // BIC
        case 15: alu=0x2a200000;break; // MVN
        default:return false;
        }
        const bool compare=kind==10 || kind==11;
        const bool unary=kind==13 || kind==15;
        if(compare && (!set || d))return false;
        if(set && !compare && kind!=2 && kind!=4)return false;
        if(unary?n!=0:!load(9,n))return false;
        if(op&(1u<<25)){
            const U v=std::rotr(op&255,2*s);
            if(!emit(0x5280000a|((v&65535)<<5)) ||
               (v>>16 && !emit(0x72a0000a|((v>>16)<<5))))return false;
        }else if(!load(10,m))return false;
        if(!emit(alu|(U(set)<<29)|(10<<16)|((unary?31u:9u)<<5)|11))return false;
        if(set && (!emit(0xd53b420c) || !emit(0xb9003c0c)))return false; // NZCV
        return compare || store(11,d);
    }
    bool append(U word){
        U cond=word>>28;
        if(cond==15)return false;
        const U skip=used;
        // NZCV stays live across the leaf. The only flag-writing native
        // operations are ADD/SUB with the original ARM S bit.
        if(cond<14 && !emit(0x54000000|(cond^1)))return false;
        if(!body(word&0xfffffff))return false;
        if(cond<14)words[skip]|=(used-skip)<<5;
        return true;
    }
    bool execute(Context& c){
        static_assert(offsetof(Context,r)==0 && offsetof(Context,flags)==60);
        if(!emit(0xd65f03c0))return false; // ret
        const long page=sysconf(_SC_PAGESIZE);
        if(page<long(sizeof(words)))return false;
        auto mem=static_cast<char*>(mmap(nullptr,page,PROT_READ|PROT_WRITE,
                                        MAP_ANONYMOUS|MAP_PRIVATE,-1,0));
        if(mem==MAP_FAILED)return false;
        std::memcpy(mem,words.data(),used*4);
        __builtin___clear_cache(mem,mem+used*4);
        const bool ready=mprotect(mem,page,PROT_READ|PROT_EXEC)==0;
        if(ready)reinterpret_cast<void(*)(Context*)>(mem)(&c);
        munmap(mem,page);
        return ready;
    }
};

#endif

// The entire hole must be immutable, supported and followed by an AOT entry.
// Nothing executes until every slot has passed validation.
template<class State,class Read>
U recoverLeaf(State& state,Context& c,Status reason,Wide elapsed,Wide budget,U base,
              std::span<const U> entries,Read read,bool dual=false){
    if(reason!=unsupported && reason!=bad_target)return 0;
    U pc=reason==bad_target?c.missing_target:c.fault_pc;
    if(!c.ram || pc<base || c.base!=base || (pc&3) || !budget)return 0;
    U first=(pc-base)/4;
    if(first>=entries.size() || entries[first]!=~0u)return 0;
    auto& oldest=state.recent[state.recoveries%std::size(state.recent)];
    if(state.recoveries>=std::size(state.recent) && elapsed-oldest<State::window)return 0;
    EmergencyLeaf leaf;
    if(!leaf.start())return 0;
    U n=0;
    while(first+n<entries.size() && entries[first+n]==~0u){
        const U off=(first+n)*4;
        U op;
        if(n==State::maxGap || n>=budget || Wide(off)+4>c.size || !read(off,op) ||
           std::memcmp(c.ram+off,&op,4))return 0;
        if(dual && (op&0xfff00090)==0xe7000010){
            if(!leaf.dual(op))return 0;
        }else if(!leaf.append(op))return 0;
        ++n;
    }
    if(first+n==entries.size() || !leaf.execute(c))return 0;
    oldest=elapsed;
    ++state.recoveries;
    state.slots.fetch_add(n,std::memory_order_relaxed);
    c.fault_pc=pc+4*n;c.missing_target=0;
    return n;
}
}
