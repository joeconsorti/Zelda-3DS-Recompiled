// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/materials.hpp"
#include <cstring>
namespace saria::port::MmColors {
inline void mapMarker(const Draw::Constants& d,U program,Vertex& v){
    // The world-map pin strip samples a repeated RGBA atlas. Only its
    // coverage is modulated. Leave the cursor and label quads alone.
    if(!program && d.width==512 && d.height==256 &&
       v.uv[0]>=360.f/512 && v.uv[0]<=426.f/512 &&
       v.uv[1]>=430.f/256 && v.uv[1]<=476.f/256 &&
       v.color[0]==0 && v.color[1]==0 && v.color[2]==0)
        v.color[0]=v.color[1]=v.color[2]=1;
}
inline void pickup(MaterialData& data,const unsigned char* row){
    // The unlit pickup combiners add a highlight to the primary
    // color. The SDK loads that color from the live float register 8
    // (5e9e7c / 610908). CMB +a4 is black for these materials.
    if(data.program==431 || data.program==433 || data.program==434)
        std::memcpy(data.diffuse,row+16,sizeof(data.diffuse));
}
// The Soaring orb's material is opaque in the archive. Both its live
// constant 4 and vertex alpha remain at 1 during expansion. Derive the
// fade from its animated radius, independent of update or display rate.
// The elongated departure and the streaks use the same material.
inline void soaring(Draw& d,MaterialData& data){
    if(data.program!=426 || d.count!=1536 || d.mode<SceneModes ||
       U(d.mode)-SceneModes>=materialBaseCount)return;
    const auto& pose=d.params.model;
    auto scale=[&](int i){
        const auto& r=pose[i];
        return std::sqrt(r[0]*r[0]+r[1]*r[1]+r[2]*r[2]);
    };
    const float radius=scale(0);
    if(!(radius>.32f && radius<1.f && std::abs(scale(1)-radius)<.002f &&
         std::abs(scale(2)-radius)<.002f))return;
    auto target=materialStates[U(d.mode)-SceneModes];
    target.blend=1;target.write=0;target.source=6;target.destination=7;target.operation=0;
    // Use the precompiled source-alpha variant with the same winding.
    for(U i=0;i<materialBaseCount;++i)if(materialStates[i]==target){
        d.mode=SceneMode(SceneModes+i);
        float x=std::clamp((radius-.32f)/.39f,0.f,1.f);
        auto& rgba=data.colors[4];
        U a=U(std::lround(float(rgba>>24)*(1.f-x*x*(3.f-2.f*x))));
        rgba=(rgba&0xffffffu)|(a<<24);
        return;
    }
}
// The opening forest has two vertically single-tile tree strips. One uses
// [-1,0] in V. Bring that row into [0,1] before clamping, leaving the
// horizontal repetitions intact. Otherwise linear taps wrap from roots
// into the sky and the outermost branches sample the opposite edge.
inline void forest(Draw& d,MaterialData& data){
    auto& p=d.params;
    if(data.program==242 && p.width==256 && p.height==256 && d.mode==SceneModes+2){
        const bool distant=p.texel==(preparedTexture|441998480u/4);
        if(!distant && p.texel!=(preparedTexture|441736336u/4))return;
        auto& layer=data.layers[0];
        if(distant && d.count==144)layer.matrix[1][3]+=1.f;
        U edges=distant?0x800u:0xa00u;
        d.sampling=(d.sampling&~0xf00u)|edges;
        layer.sampling=(layer.sampling&~0xf00u)|edges;
        return;
    }
    // The mask program (634) consumes live constant 0 as its reveal.
    // The companion meshes use constant 4 for coverage, which stays at
    // 255 during the same animation. Apply the envelope once, before
    // interpolation, without changing the shared material or the mask.
    if(p.texel!=(preparedTexture|91722912u/4) && p.texel!=(preparedTexture|91706528u/4))return;
    if(data.program!=400 && data.program!=614 && data.program!=632)return;
    const U amount=data.colors[0]>>24;
    if(amount==255 || d.mode<SceneModes || U(d.mode)-SceneModes>=materialBaseCount)return;
    auto target=materialStates[d.mode-SceneModes];
    target.blend=1;target.write=0;target.source=6;target.destination=7;target.operation=0;
    for(U i=0;i<materialBaseCount;++i)if(materialStates[i]==target){
        d.mode=SceneMode(SceneModes+i);
        const U alpha=amount<=1?0:amount;
        auto& c=data.colors[4];
        c=(c&0xffffffu)|((((c>>24)*alpha+127)/255)<<24);
        // Preserve the cutout contour while the coverage ramps up.
        d.sampling=(d.sampling&~255u)|((d.sampling&255)*alpha/255);
        return;
    }
}
}
