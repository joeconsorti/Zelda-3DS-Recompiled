// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "joker_audio.hpp"

namespace saria {
// Cross-check title-side lookups against the independently prepared policies
// and archive values. Called only at a stopped checkpoint, on a scratch stack.
inline bool verifyMetadata(port::Platform& host, JokerAudio& sound,
                           const phone::Executable& exe,Context c){
    auto& ram=host.ram;
    auto word=[&](U offset){
        U v;
        if(offset>sound.infoSize-4)throw std::runtime_error("out-of-range INFO offset");
        std::memcpy(&v,sound.sequence+sound.infoOffset+offset,4);
        return v;
    };
    const U output=c.r[13]-0x100;
    c.r[13]=output-0x100;
    c.remaining=16000000;
    auto query=[&](U pc,U owner,U id,U expected){
        auto child=c;
        child.r[0]=owner;child.r[1]=id;child.r[2]=output;child.r[14]=0xfffffff0;
        const Status rc=exe.run(&child,pc);
        c.remaining=child.remaining;
        if(rc==bad_target && child.missing_target==0xfffffff0 && child.r[13]==c.r[13] &&
           child.r[0]==expected)return true;
        printf("Query %x id=%x rc=%u returned %x expected %x pc=%x\n",pc,id,rc,child.r[0],expected,child.fault_pc);
        return false;
    };
    const U table=8+word(12);
    if(word(table)!=host.cueCount())return false;
    U muted=0;
    for(U k=0;k<host.cueCount();k++){
        U row=table+word(table+8+8*k),id=0x01000000+k;
        U flags=word(row+20);
        U user=word(row+20+4*std::popcount(flags));
        U group=word(row+4)&255;
        U volume=word(row+8)&255;
        if(!volume)++muted;
        if((host.policy(k).player&127)!=group || !query(0x1c66fc,JokerAudio::archive,id,user) ||
           !query(0x180248,JokerAudio::archive,id,1) ||
           ram.get(output)!=word(row) || ram.get(output+4)!=word(row+4) || ram.get(output+16)!=volume ||
           !query(0x145cc8,0x7ce458,id,group))return false;
    }
    const U players=8+word(8+44);
    if(word(players)!=10)return false;
    for(U i=0;i<10;i++){
        U row=players+word(players+8+8*i);
        if(!query(0x198aac,JokerAudio::archive,0x04000000+i,1) || ram.get(output)!=word(row))return false;
    }
    if(!query(0x180248,JokerAudio::archive,0x01000000+host.cueCount(),0))return false;
    // Run the compiled SDK below the intercepted 0x17bf64 wrapper, with
    // a real initialized archive, an empty handle and no start options.
    // A zero request during a scene transition is not cue zero.
    if(!query(0x180248,JokerAudio::archive,0,0) ||
       !query(0x180248,JokerAudio::archive,0x01000000,1))return false;
    const U handle=JokerAudio::streamPlayer+0x4cc;
    if(!ram.put(output,0) || !ram.put(c.r[13],0))return false;
    for(U id:{0u,~0u,0x02000000u,0x01000000u+host.cueCount()}){
        auto child=c;
        child.r[0]=JokerAudio::engine;child.r[1]=output;child.r[2]=id;
        child.r[3]=0;child.r[14]=0xfffffff0;
        auto rc=exe.run(&child,0x5d1e38);
        U expected=id==~0u?2u:3u;
        if(rc!=bad_target || child.missing_target!=0xfffffff0 || child.r[13]!=c.r[13] ||
           child.r[0]!=expected || ram.get(output)){
            printf("Rejected start id=%x rc=%u pc=%x returned=%u expected=%u\n",
                   id,rc,child.fault_pc,child.r[0],expected);
            return false;
        }
        for(bool stream:{false,true}){
            auto probe=c;
            probe.r[0]=stream?JokerAudio::streamEngine:JokerAudio::engine;
            probe.r[1]=stream?handle:output;probe.r[2]=id;
            if(!sound.start(host,probe,0) || probe.r[0]!=expected)return false;
        }
    }
    printf("Invalid starts agree with compiled SDK, zero distinct from typed row zero\n");
    printf("Archive comparison: all %u cue metadata, user parameters, player IDs and 10 player limits agree, %u zero-volume IDs\n",host.cueCount(),muted);
    return true;
}
}
