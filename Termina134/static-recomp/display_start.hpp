// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdexcept>
namespace saria::port {
// Same ownership boundary as the native OOT display path in offline/emit.cpp.
// In this SDK r4 already points at the graphics object. No intermediate
// reload is necessary before the success epilogue.
inline void nativeDisplay(std::vector<U>& text){
    auto at=[&](U pc,U expected)->U&{
        auto& op=text.at((pc-0x100000)/4);
        if(op!=expected)throw std::runtime_error("unrecognized MM display routine");
        return op;
    };
    at(0x5c6ea0,0xe92d4070);
    at(0x5c6ee8,0xe92d4ff0);
    at(0x144b70,0xe92d4070);
#ifdef TERMINA_DIRECT
    // Pin all three BLs, including the literal used for the HUD target.
    at(0x106eb8,0xe59f11a4);
    at(0x107064,0x401);
    at(0x106ec0,0xeb003ada);
    at(0x106fd0,0xe3a01b01);
    at(0x106fd4,0xeb003a95);
    at(0x1070f4,0xe3a01e41);
    at(0x1070f8,0xeb003a4c);
    // Project Restoration rst_fast_transform, translated to US Rev 1.
    // The D-pad owns independent mask slots. Skip the four checks for a
    // duplicate equipped mask, including the rolling and first-person paths.
    at(0x1db0ec,0x15c40200)=0xe320f000;
    at(0x1e74fc,0xea000001)=0xea000015;
    at(0x1edda4,0x0a00003b)=0xea00003b;
    at(0x1f76bc,0xea000001)=0xea000052;
    at(0x1eb450,0x00000c03)=0x00000cf3;
    // DekUI ScheduleRows. These are the nine US 1.1 window and cursor edits.
    at(0x5ad4ec,0xe2408002)=0xe1a08000;
    at(0x5ad4f0,0xe280a006)=0xe280a008;
    at(0x5abd88,0xe2416002)=0xe1a06001;
    at(0x5abd90,0xe2817006)=0xe2817008;
    at(0x5abdb8,0xe3580002)=0xe3580000;
    at(0x5abdc4,0x0a00005f)=0xe320f000;
    at(0x5b2768,0xe3520003)=0xe3520007;
    at(0x5b2794,0xe2400002)=0xe2400006;
    at(0x5aad2c,0xe2800004)=0xe2800008;
    at(0x5af3a0,0xe2800004)=0xe2800008;
    at(0x5d017c,0xe92d4ff0);
    at(0x5ea054,0xe92d4ff0);
    at(0x5e6754,0xebed69ad);
    at(0x5e944c,0xebed5e6f);
    at(0x5e9484,0xebed5e61);
    at(0x5e5d8c,0xebedc34e);
    at(0x5e5d7c,0xebed317f);
#endif
    auto forward=[](U pc,U to){return 0xea000000u|((to-pc-8)/4);};
    at(0x11b3c0,0xeb00501a); // OpenDisplay
    at(0x11b3e0,0xe59f0760); // callback 0
    at(0x11bdd8,0xe3a00000); // select default list
    at(0x11bdf8,0xe8bd8ff0);
    at(0x11b3cc,0xeb0050d7)=forward(0x11b3cc,0x11b3e0);
    at(0x11b434,0xe35b0000)=forward(0x11b434,0x11bdd8);
}
}
