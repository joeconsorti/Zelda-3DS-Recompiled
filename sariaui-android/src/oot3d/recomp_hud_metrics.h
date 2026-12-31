// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
namespace OOT3D::RecompHUD {
// Match the MM3D controller HUD on the 400 x 240 drawing surface.
// Scale the whole four-item diamond about its top/right margins.
constexpr float ItemScale=.70f, Ring=32*ItemScale, Bezel=1.12f;
constexpr float ItemX=400-7-(16+25)*ItemScale, ItemY=4+(16+25.5f)*ItemScale;
constexpr float ItemDX=25*ItemScale, ItemDY=25.5f*ItemScale;
constexpr float RadarWidth=200*.435f,RadarHeight=176*.435f;
struct Fit {float scale,dx,dy;};
inline Fit FitRadar(float width,float height,bool top){
    // Preserve the shape of the room. A single transform positions the
    // map, compass pins and both player arrows within the paper.
    constexpr float margin=3;
    float s=std::min({(RadarWidth-2*margin)/width,(RadarHeight-2*margin)/height,2.5f});
    return {s,(width*s-RadarWidth)*.5f,(top?-1:1)*(height*s-RadarHeight)*.5f};
}
}
