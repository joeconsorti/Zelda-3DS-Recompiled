// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../frame.hpp"
#include <algorithm>
#include <cmath>

namespace saria::port {
struct ScreenEdges {
    // Target lock and cinematics submit two untextured strips on the
    // native 400 x 240 canvas. Match only strips anchored to an outer edge.
    static bool letterbox(Draw::Constants& p,const Draw& d,float span,float gameFraction=1.f){
        if(d.screen || d.count!=4 || (p.flags&1) || p.width || p.height ||
           p.projection[3][2] || std::abs(p.model[0][0]-400)>.05f ||
           std::abs(p.model[0][3]-200)>.05f)return false;
        auto& row=p.model[1];
        const float h=std::abs(row[1]);
        if(!(h>0 && h<120))return false;
        const bool top=std::abs(row[3]-h*.5f)<.05f;
        if(!top && std::abs(row[3]-(240-h*.5f))>=.05f)return false;
        // Preserve the animated inner edge, including the 16:9 framing
        // used during transformations. Extend over any presentation margin.
        const float fit=std::min(1.f,span/(240.f*16/9));
        const float inset=h*fit+120*(1-fit)*std::min(1.f,h/14);
        const float size=inset+(120-inset)*(1-std::min(gameFraction,1.f));
        p.model[0][0]=400; p.model[0][3]=200;
        row[1]=std::copysign(size,row[1]);
        row[3]=top?size*.5f:240-size*.5f;
        return true;
    }
};
}
