// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace OOT3D::Assets {
// Draw the fallback cross directly in the UI atlas on local import.
// The four faces share a rounded rim, gold direction marks and a central pip.
inline std::uint32_t DpadPixel(unsigned x,unsigned y) {
    const float dx=std::abs(float(x)-51.5f),dy=std::abs(float(y)-51.5f);
    const float u=std::max(dx,dy),v=std::min(dx,dy);
    const float a=u-45.f,b=v-12.f;
    const float edge=std::min(std::max(a,b),0.f)+
        std::hypot(std::max(a,0.f),std::max(b,0.f))-5.f;
    if(edge>=.5f)return 0;
    if(edge> -2.f)return 0x201a1300u+unsigned(255*std::min(1.f,.5f-edge));
    if(edge> -5.f)return 0xf5d689ffu;
    if((u>28 && u+v<39) || dx+dy<7)return 0xffe097ffu;
    const unsigned tint=(103-y)/6;
    return 0x13231ff2u + tint*0x01010100u;
}
}
