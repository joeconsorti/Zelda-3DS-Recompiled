// SPDX-License-Identifier: GPL-2.0-or-later
// Build once with each game's static-recomp/port on the include path.
#include "render/screen_edges.hpp"
#include <cassert>
using namespace saria::port;
int main(){
    for(float span:{320.f,400.f,240.f*16/9,560.f,240.f*32/9})
    for(float heightFraction:{1.f,.9f,27.f/64.f})
    for(float h:{.25f,7.f,14.f})for(bool top:{false,true}){
        Draw d{};
        d.count=4;
        auto& m=d.params.model;
        m[0][0]=400;m[0][3]=200;
        m[1][1]=h;m[1][3]=(top?h*.5f:240-h*.5f)+.001f;
        auto p=d.params;
        assert(ScreenEdges::letterbox(p,d,span,heightFraction));
        const float half=p.model[1][1]*.5f;
        assert(std::abs(p.model[1][3]+(top?-half:half)-(top?0:240))<.001f);
        const float atLock=120-106*std::min(1.f,span*9/3840);
        assert(std::abs(120-2*half-(120-h*atLock/14)*heightFraction)<.001f);
        assert(p.model[0][3]==200 && p.model[0][0]==400);
        p=d.params;p.model[1][3]=120;
        assert(!ScreenEdges::letterbox(p,d,span));
        p=d.params;p.width=p.height=128;
        assert(!ScreenEdges::letterbox(p,d,span));
        d.screen=1;p=d.params;
        assert(!ScreenEdges::letterbox(p,d,span));
    }
}
