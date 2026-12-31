// SPDX-License-Identifier: GPL-2.0-or-later
#include "oot3d/hud_buttons.h"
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
    check(240.f*32/9,227,0);
    check(240.f*16/9,13,0);
    check(320,0,30);
    check(400,0,0);
    // Controller HUD keeps the minimap on the bottom in both kinds of room.
    gameplay_touch_visible=false;
    Layout physical{};
    MinimapBottomRight(physical[Minimap]);
    MinimapBottomRight(physical.outside_minimap);
    SetLayout(physical,false);
    auto bottom=[&](float span,int dx,int dy){
        nativeSpan=span;
        auto h=GetEffectiveLayout();
        const auto& a=h[AButton];
        const auto b=OOT3D::HUDButtons::GetEffectiveLayout().buttons[OOT3D::HUDButtons::B];
        assert(!b.enabled);
        namespace Buttons=OOT3D::HUDButtons;
        const auto cluster=Buttons::GetEffectiveLayout();
        const auto mesh=Buttons::MakeGeometry(cluster,{},1.f,false);
        assert(mesh.circles.count==8); // Two mirrored halves per slot.
        constexpr float x[]{364.3f,346.8f,364.3f,381.8f},y[]{15.2f,33.05f,50.9f,33.05f};
        for(unsigned k=0;k<4;++k){
            const auto visible=Buttons::ButtonPose(cluster,Buttons::X+k);
            assert(visible);
            const auto pose=*visible;
            assert(std::abs(pose.x-x[k]-dx)<.51f && std::abs(pose.y-y[k]+dy)<.51f);
            assert(std::abs(Buttons::BubbleWidth(Buttons::X+k)*pose.scale*1.12f-22.4f)<.001f);
        }
        assert(std::abs(ActionAnchorX+a.x-302-dx)<.51f && std::abs(ActionAnchorY+a.y-23+dy)<.51f);
        assert(std::abs(b.pose.x-267-dx)<.51f && std::abs(b.pose.y-23+dy)<.51f);
        assert(!h.minimap_top_right && h.minimap_lock_corner);
        for(auto pose:{h[Minimap],h.outside_minimap}){
            assert(OOT3D::MinimapControl::ValidPose(pose));
            assert(pose.x==264+dx && pose.y==dy);
        }
    };
    bottom(320,0,30);
    bottom(400,0,0);
    bottom(240.f*16/9,13,0);
    bottom(520,60,0);
    bottom(640,120,0);
    bottom(240.f*32/9,227,0);
    std::puts("Recompiled HUD corner anchors and centered timers passed");
}
