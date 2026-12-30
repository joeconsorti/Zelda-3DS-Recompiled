// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>

namespace saria::port::flare {
using Word=std::uint32_t;
constexpr Word invalid=~0u;
inline std::atomic<Word> visibleAt{invalid};
inline bool daytime(Word clock){return clock>0x4000 && clock<0xc000;}
inline bool onScreen(Word xy){return (xy&65535)<400 && (xy>>16)<240;}
inline bool nearby(Word a,Word b){
    return onScreen(a) && onScreen(b) && std::abs(int(a&65535)-int(b&65535))<=12 &&
           std::abs(int(a>>16)-int(b>>16))<=12;
}
inline bool openSky(const std::uint16_t* depth){
    // Native visibility takes the majority of nine far-plane samples.
    unsigned clear=0;
    for(unsigned i=0;i<9;i++)clear+=depth[i]==65535;
    return clear>=5;
}
}
