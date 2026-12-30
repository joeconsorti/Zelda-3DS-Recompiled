// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../platform.hpp"
#include <cassert>

namespace saria::port {
// Run in an isolated process, before the game's allocator owns the scratch
// space. These are the actual US Rev 1 player and instrument lookup routines.
inline void checkBanks(Platform& app){
    Wide bytes{};
    auto* archive=saria_asset(&app.assets,"sound/QueenSound.bcsar",&bytes);
    constexpr U player=0xc00000,args=player+256,bank=0xc01000;
    auto& ram=app.ram;
    auto c=app.main;
    c.r[13]-=32;
    U result{};
    std::memset(ram.at(player,256),0xff,256);
    assert(app.callback(c,0x40744c,player,result));
    for(U i=0;i<4;++i)assert(!ram.get(player+0xe8+4*i));

    // The program in sound 1409 uses slot 1, CSAR bank 4. Include a
    // successful lookup on either end of the valid program interval.
    constexpr U at=0xf2ae0,size=2700;
    assert(archive && bytes>=at+size && !std::memcmp(archive+at,"CBNK",4));
    std::memcpy(ram.at(bank,size),archive+at,size);
    assert(ram.get(bank+12)==size);
    ram.put(args,27);ram.put(args+4,56);ram.put(args+8,92);
    for(U ptr:{0u,bank}){
        c.r[1]=ptr;c.r[2]=args;c.r[3]=0;
        assert(app.callback(c,0x40e1f0,player,result) && !result);
    }
    c.r[1]=bank;
    assert(app.callback(c,0x30ab10,player,result));
    c.r[1]=args;c.r[3]=56;ram.put(c.r[13],92);
    for(U program:{0,21,22,27}){
        c.r[2]=program;
        assert(app.callback(c,0x40d82c,player,result) && result==(program<22));
    }
    std::puts("Compiled player bank initialization, null and range checks passed");
}
}
