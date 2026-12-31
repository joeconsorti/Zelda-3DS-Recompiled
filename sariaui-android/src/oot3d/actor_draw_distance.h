// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to SariaUI-v1.0.0. Project revision 2026-12-30.
#pragma once
#include "recomp_guard.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace OOT3D::ActorDrawDistance {
using U32=std::uint32_t;
constexpr float Minimum=1.f,Maximum=3.75f,Default=Maximum;
inline std::atomic<float> multiplier{Default};
inline std::atomic<bool> dirty{false};
constexpr U32 FirstSVC=0xfff600;
struct Site {U32 pc,word,actor_register,offset;bool squared;unsigned fp_register=2;};
constexpr std::array<Site,4> Sites{{
    // Actor_DrawAll's inlined visibility test: S2 = actor->uncullZoneForward.
    // All 12 categories pass here, including NPCs, signs, gates and bushes.
    {0x4619f8,0xed941a3f,4,0xfc,false},
    // Obj_Mure2 spawns/despawns grass and rock groups using XZ distance squared.
    // Scale only the loaded comparison factor, retaining native hysteresis.
    {0x3b30d4,0xed951a77,5,0x1dc,true},
    {0x3aefe8,0xed951a77,5,0x1dc,true},
    // Fishing's pooled reeds/lily pads have their own forward distance and
    // opacity ramp. Extend its comparison, leaving fade and interaction alone.
    {0x3b5ea8,0xedd40a0e,4,0x38,false,1},
}};
// Verified against the USA executable. Do not hook camera placement/targeting
// visibility tests: those use similar code but are not rendering decisions.




template<class M> bool CodeMatches(M& m) {
    return RecompGuard::matches(m,0x4619f8, 44, 0xc1506b8425c8a465ULL) && RecompGuard::matches(m,0x3b30bc, 14, 0x299a98f36758cc6cULL) &&
        RecompGuard::matches(m,0x3aefd0, 14, 0x85dd7dcd0daac8f9ULL) && m.Read(0x461bc4)==0xe350000c &&
        m.Read(0x3b320c)==0x535544 && m.Read(0x3af0b0)==0x535550 &&
        RecompGuard::matches(m,0x3b5ea4, 12, 0xc5d09a06beac8b4bULL) && m.Read(0x3b5f14)==0x59df84 &&
        m.Read(0x3b5f40)==0x42c80000;
}
inline U32 Instruction(U32 pc,U32 word) {
    for(unsigned i=0;i<Sites.size();++i)
        if(pc==Sites[i].pc && word==Sites[i].word)return 0xef000000|(FirstSVC+i);
    return word;
}
inline float Clamp(float value) {
    return std::isfinite(value)?std::clamp(value,Minimum,Maximum):Minimum;
}
inline U32 Scale(U32 word,float factor,bool squared=false) {
    factor=Clamp(factor);
    if(factor==1.f)return word; // Exact native bits, including signed zero.
    const float value=std::bit_cast<float>(word);
    if(!std::isfinite(value) || value<=0)return word;
    if(squared)factor*=factor;
    const float extended=value*factor;
    return std::isfinite(extended)?std::bit_cast<U32>(extended):word;
}
template<class M,class R,class F> void Handle(M& m,R& r,F& f,unsigned index) {
    if(index>=Sites.size())return;
    const auto& site=Sites[index];
    // Replay the displaced VLDR. No actor fields, matrices, room rules,
    // clipping planes, fade counters or persistent guest allocations change.
    const auto original=m.Read(r[site.actor_register]+site.offset);
    if(original)f[site.fp_register]=Scale(*original,multiplier.load(),site.squared);
}
}
