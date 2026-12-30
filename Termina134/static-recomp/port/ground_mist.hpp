// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mist_attack.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace saria::port {
// Game thread snapshot. No access to live actor memory on the GPU thread.
struct MistWater {
    struct Box {
        int16_t x,y,z,width,depth;
        bool operator==(const Box&)const=default;
    };
    std::array<Box,64> boxes{};
    U count{};
    bool operator==(const MistWater& other)const{
        return count==other.count && std::equal(boxes.begin(),boxes.begin()+count,other.boxes.begin());
    }
    // Snapshot live collision heights on the game thread. Room 63 is
    // shared. The native surface query excludes flagged inactive volumes.
    template<class Memory> bool capture(const Memory& ram,U play){
        count=0;
        const U header=ram.get(play+0xab0);
        if(!header || header>=0x40000000)return true;
        const U n=ram.get(header+0x16)&65535,base=ram.get(header+0x28);
        if(!n || !base)return true;
        if(n>1024 || base>=0x40000000)return false;
        const auto* src=ram.at(base,n*16);
        if(!src)return false;
        const U room=ram.get(play+0xc260)&255;
        for(U i=0;i<n;++i){
            U flags{};
            std::memcpy(&flags,src+16*i+12,4);
            const U id=(flags>>13)&63;
            if((id!=63 && id!=room) || (flags&0x80000))continue;
            Box box{};
            std::memcpy(&box,src+16*i,sizeof(box));
            if(box.width<=0 || box.depth<=0)continue;
            if(count==boxes.size())return false;
            boxes[count++]=box;
        }
        return true;
    }
    bool submerged(int x,int z,float y)const{
        // One six-unit terrain texel of guard space for bilinear filtering.
        for(U k=0;k<count;++k){
            const auto& b=boxes[k];
            if(y<b.y && x>=b.x-6 && x<=b.x+b.width+6 &&
               z>=b.z-6 && z<=b.z+b.depth+6)return true;
        }
        return false;
    }
};
struct GroundMist {
    U actor{};
    float x{},y{},z{},seconds{};
    U scene{};
    float density{1},wind{1};
    bool grounded{true};
    MistAttack attack{};
    MistWater water{};
    template<class Memory> void captureAttack(const Memory& ram){
        attack={};
        if(!actor)return;
        using A=MistAttack;
        constexpr float radians=3.14159265f/32768.f;
        const U form=ram.get(actor+0x1ff)&255;
        const U flags=ram.get(actor+0x11db8);
        const float yaw=int16_t(ram.get(actor+0xc2))*radians;
        // Curled Goron phase 1 is airborne. Phase 2 starts the quake.
        if(form==1 && (flags&0x1000) && (ram.get(actor+0x11e4c)&255)==2 && grounded){
            attack={A::Slam,yaw,69.f};return;
        }
        if(form==3 && (flags&0x100000)){attack={A::Spin,yaw,39.f};return;}
        const U state=ram.get(actor+0x11e3a);
        const U anim=state&255,active=(state>>8)&255;
        if(form>4 || (active!=1 && active!=255))return;
        if(form==1){attack={A::Goron,yaw,44.f,anim};return;}
        if(form==2){attack={A::Zora,yaw,37.f,anim};return;}
        const U damage=ram.get(actor+0xa14+0x18);
        attack={form==3 || (anim>=0x21 && anim<0x80)?A::Spin:A::Swing,yaw,
                form==0 || (damage&(1u<<24))?62.f:form==3?39.f:36.f,anim};
        attack.blade(ram,actor,actor+0xa14,x,y,z);
    }
    void environment(U room,U clock,bool wet,bool gust){
        scene=room;
        // Clock units wrap at midnight. Smooth dawn and dusk changes.
        const float hour=(clock&65535)*24.f/65536.f;
        const float dawn=std::max(0.f,1.f-std::abs(hour-6.f)/4.f);
        const float night=std::clamp((std::abs(hour-12.f)-5.f)*.5f,0.f,1.f);
        density=.65f;
        wind=gust?2.f:1.f;
        switch(room){
        case 0:case 0x45:case 0x46:density=1.55f;break; // Swamp and Woodfall
        case 0x40:case 0x64:case 0x65:density=1.05f;break;
        case 0x43:density=1.45f;break; // Ikana graveyard
        case 0x1c:case 0x4d:case 0x50:case 0x5b:case 0x5c:
            density=.94f;wind+=1.2f;break;
        case 0x2d:density=.31f+.46f*dawn;break; // Termina Field
        case 0x6e:case 0x70:density=.48f;break; // Lawns in town
        }
        density*=.84f+.36f*night+.25f*dawn+(wet?.38f:0.f);
    }
    static GroundMist mix(GroundMist a,GroundMist b,float t){
        if(!a.actor || a.actor!=b.actor || a.scene!=b.scene || b.seconds<a.seconds || b.seconds-a.seconds>.1f ||
           std::abs(a.x-b.x)+std::abs(a.y-b.y)+std::abs(a.z-b.z)>96.f)return b;
        return {b.actor,std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t),std::lerp(a.z,b.z,t),
                std::lerp(a.seconds,b.seconds,t),b.scene,std::lerp(a.density,b.density,t),std::lerp(a.wind,b.wind,t),a.grounded && b.grounded,t<.5f?a.attack:b.attack,b.water};
    }
    // The two shadow tiles have identical orientations. When mist is enabled
    // the shader derives the actor basis from the large tile. Keep both
    // snapped translations intact and fit the mist inside Vulkan's 128 bytes.
    void encode(float* pc,const float (&view)[3][4])const{
        if(!actor)return;
        constexpr float k=.70710678f;
        const float dx=x-view[0][3],dy=y-view[1][3],dz=z-view[2][3];
        if(!(dx*dx+dy*dy+dz*dz<800.f*800.f))return;
        pc[24]=k*(dx-dz);pc[25]=dy;pc[26]=k*(dx+dz);
        pc[30]=1.f;
    }
};
struct MistTrail {
    GroundMist last{};
    Wide tick{};
    GroundMist reset(){return last={};}
    GroundMist step(U actor,const void* position,Wide now){
        if(!actor || !position)return reset();
        float p[3];std::memcpy(p,position,sizeof p);
        for(float v:p)if(!(std::abs(v)<100000.f))return reset();
        GroundMist next{actor,p[0],p[1],p[2],float(now/60.)};
        const float dx=last.x-next.x,dz=last.z-next.z;
        if(actor==last.actor && now>=tick && now-tick<=4 &&
           dx*dx+dz*dz<64.f*64.f && std::abs(last.y-next.y)<32.f){
            // Smooth vertical gait without delaying horizontal interaction.
            float keep=1.f;
            for(Wide i=tick;i<now;++i)keep*=.92f;
            next.y=std::lerp(last.y,next.y,1.f-keep*keep);
        }
        tick=now;
        return last=next;
    }
};
}
