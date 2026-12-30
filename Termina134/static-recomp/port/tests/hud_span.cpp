// SPDX-License-Identifier: GPL-2.0-or-later
#include "oot3d/hud_layout.h"
#include <cassert>
#include <cstdio>

int main(){
    using namespace OOT3D::HUD;
    gameplay_touch_visible=true;
    const auto base=GetEffectiveLayout();
    assert(base.minimap_top_right);
    auto check=[&](float span,int horizontal,int vertical){
        nativeSpan=span;
        const auto h=GetEffectiveLayout();
        for(auto i:{Hearts,Magic,Keys,Rupees})assert(h[i].x==base[i].x-horizontal);
        for(auto i:{Minimap,AButton,TargetIndicator})assert(h[i].x==base[i].x+horizontal);
        assert(h.outside_minimap.x==base.outside_minimap.x+horizontal);
        for(auto i:{Hearts,Magic,Minimap,Carrots})assert(h[i].y==base[i].y-vertical);
        for(auto i:{Rupees,Keys,Timer})assert(h[i].y==base[i].y+vertical);
        assert(h[Timer].x==base[Timer].x && h[Carrots].x==base[Carrots].x);
    };
    check(512,56,0);
    check(640,120,0);
    check(240.f*16/9,13,0);
    check(320,0,30);
    check(400,0,0);
    std::puts("Recompiled HUD corner anchors and centered timers passed");
}
