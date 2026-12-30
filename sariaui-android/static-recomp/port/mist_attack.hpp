// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace saria::port {
struct MistAttack {
    enum Kind { None,Swing,Zora,Goron,Spin,Slam } kind{};
    float yaw{},reach{};
    U animation{};
    // Only trust enabled attack quads owned by the player. A newly
    // started animation may precede its first usable swept blade.
    template<class Memory> void blade(const Memory& ram,U actor,U base,float x,float y,float z){
        float extent=0;
        for(U q=base;q<base+2*0x80;q+=0x80){
            if(ram.get(q)!=actor || !(ram.get(q+0x10)&1) || ((ram.get(q+0x14)>>8)&255)!=3)continue;
            float corners[4][3];
            auto* data=ram.at(q+0x40,sizeof corners);
            if(!data)continue;
            std::memcpy(corners,data,sizeof corners);
            for(auto& p:corners){
                float dx=p[0]-x,dz=p[2]-z,r2=dx*dx+dz*dz;
                if(std::abs(p[1]-y)<120 && r2>12*12 && r2<110*110)extent=std::max(extent,r2);
            }
        }
        if(extent>0)reach=std::clamp(std::sqrt(extent),18.f,70.f);
    }
};

// One envelope per attack, advanced at the wake rate, never per display frame.
struct MistImpulse {
    MistAttack source{};
    float age{},originX{},originZ{},fx{},fz{},radius{},phase{},turn{};
    bool active{};
    void update(MistAttack a,bool trigger,float x,float z,float dt,bool clear){
        using A=MistAttack;
        if(clear)*this={};
        if(trigger){
            source=a;age=0;originX=x;originZ=z;
        }else if(source.kind==a.kind && a.kind){
            source.reach=a.reach;
            source.yaw=a.yaw;
        }
        float duration=source.kind==A::Slam?9.f:source.kind==A::Spin?7.f:5.f;
        active=source.kind && (age<duration || (source.kind==A::Spin && a.kind==A::Spin));
        if(!active)return;
        phase=std::min(1.f,(age+.5f)/duration);
        age+=dt;
        turn=(source.animation&1)?-1.f:1.f;
        float angle=source.yaw+(source.kind==A::Swing?turn*(phase-.5f)*2.65f:0.f);
        fx=std::sin(angle);fz=std::cos(angle);
        radius=source.reach/3.f;
        if(source.kind!=A::Slam){originX=x;originZ=z;}
    }
    template<class Sample> void apply(Sample& s,float x,float z)const{
        using A=MistAttack;
        float r2=x*x+z*z;
        if(r2>(radius+3)*(radius+3))return;
        float u,v,change;
        if(source.kind==A::Spin || source.kind==A::Slam){
            float r=std::sqrt(r2);
            bool slam=source.kind==A::Slam;
            float d=(r-radius*(slam?phase:.71f))/(slam?3.6f:.49f*radius);
            float core=std::max(0.f,1.f-d*d);
            float crest=std::max(0.f,1.f-4.f*(d-.83f)*(d-.83f));
            if(core+crest==0)return;
            float out=core*(slam?.56f:.085f)/std::max(1.f,r);
            float curl=slam?0.f:turn*core*.27f/std::max(1.f,r);
            u=x*out+z*curl;v=z*out-x*curl;
            change=(slam?.32f:.12f)*(.68f*crest-core);
        }else{
            bool blade=source.kind==A::Swing;
            float along=x*fx+z*fz,across=(x*fz-z*fx)*turn;
            float a=(along-radius*(blade?.59f:.25f+.64f*phase))/(radius*(blade?.50f:.42f));
            float b=across/(blade?3.5f:source.kind==A::Goron?5.f:3.2f);
            float core=std::max(0.f,1.f-a*a-b*b);
            float edge=blade?b:std::abs(b);
            float crest=std::max(0.f,1.f-a*a-2.2f*(edge-1.f)*(edge-1.f));
            if(core+crest==0)return;
            float out=(blade?.10f:.38f)*core;
            float side=turn*core*(blade?.48f:.26f*b);
            u=fx*out+fz*side;v=fz*out-fx*side;
            change=.16f*crest-.30f*core;
        }
        s.u+=u;s.v+=v;
        float speed2=s.u*s.u+s.v*s.v;
        if(speed2>.64f){float k=.8f/std::sqrt(speed2);s.u*=k;s.v*=k;}
        s.d=std::clamp(s.d+change,-.46f,.46f);
    }
};
}
