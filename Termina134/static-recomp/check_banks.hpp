// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "joker_audio.hpp"

namespace saria {
// Probe the game's bank initializer and actual instrument lookup, using
// only the slots declared by the current sound. A neighboring sound can
// use the same track bytes with a different bank table.
inline bool checkBanks(port::Platform& host,const phone::Executable& game,Context base){
    Wide length{};
    const auto* bytes=saria_asset(&host.assets,"sound/sequence/JokerSound.bcsar",&length);
    port::SoundBlocks blocks{};
    if(!port::validSoundArchive(bytes,length,&blocks,0x02030200))return false;
    auto word=[&](Wide p){
        if(p+4>length)throw std::runtime_error("bank test: invalid archive offset");
        U result;memcpy(&result,bytes+p,4);return result;
    };
    auto row=[&](U table,U n){
        Wide start=blocks.info+Wide(word(blocks.info+table*8+4));
        if(n>=word(start))throw std::runtime_error("bank test: bad record");
        return start+word(start+8+8ull*n);
    };
    auto& mem=host.ram;
    constexpr U scratch=0x0ff00000,reader=scratch+0x8000,out=reader+0x40,sp=scratch+0x10000;
    auto* storage=mem.at(scratch,0x10100);
    if(!storage)return false;
    std::vector<unsigned char> previous(storage,storage+0x10100);
    struct Test{U id,slot,program,key,velocity;bool active;};
    constexpr Test cases[]={
        {0,2,16,56,110,false},
        {612,1,10,47,75,true},{613,1,10,47,75,false},{613,0,11,32,110,true},
        {753,1,13,83,85,false},{754,1,13,83,85,true},{753,0,25,60,95,true},
        {812,3,0,43,64,true},{813,3,0,60,110,false},{813,1,18,66,105,true},
        {2485,0,2,52,100,false},{2485,0,1,52,127,true},
        {2504,1,80,30,100,true},{2504,3,8,52,80,false},{2505,3,8,52,80,true}
    };
    auto probe=[&](Test t){
        const auto cue=row(0,t.id),meta=cue+word(cue+16),table=meta+word(meta+4);
        U id=t.slot<word(table)?word(table+4+4*t.slot):~0u;
        if(id!=~0u){
            auto file=row(6,word(row(2,id&0xffffff)));
            Wide at=blocks.files+8ull+word(file+16);
            U size=word(file+20);
            if(size<32 || size>reader-scratch || at+size>length || word(at+12)>size ||
               memcmp(bytes+at,"CBNK",4))return false;
            memcpy(storage,bytes+at,size);
        }
        auto call=[&](U pc,U r1,U r2,U r3,U* ret){
            Context c=base;
            c.remaining=100000;c.r[13]=sp;c.r[14]=0xfffffff0;
            c.r[0]=reader;c.r[1]=r1;c.r[2]=r2;c.r[3]=r3;
            auto status=game.run(&c,pc);
            if(status!=bad_target || c.missing_target!=0xfffffff0 || c.r[13]!=sp){
                printf("Bank test %u pc=%x status=%u at %x\n",t.id,pc,status,c.fault_pc);
                return false;
            }
            if(ret)*ret=c.r[0];
            return true;
        };
        mem.put(sp,t.velocity);
        U ok{};
        if(!call(0x5d5420,0,0,0,nullptr) ||
           !call(0x1cbfa4,id==~0u?0:scratch,0,0,nullptr) ||
           !call(0x60be58,out,t.program,t.key,&ok))return false;
        printf("CBNK cue=%u slot=%u program=%u available=%u\n",t.id,t.slot,t.program,ok);
        return ok==U(t.active);
    };
    memset(storage,0,0x10100);
    bool pass=true;
    for(auto t:cases)if(!probe(t)){pass=false;break;}
    memcpy(storage,previous.data(),previous.size());
    return pass;
}
}
