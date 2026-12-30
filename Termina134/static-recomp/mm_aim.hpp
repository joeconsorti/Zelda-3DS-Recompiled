// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm3d/first_person_aim.h"
#include "mm3d/stick_controls.h"
#include <chrono>
#include "port/gyro_aim.hpp"

namespace saria::port {
struct FirstPerson {
    MM3D::FirstPersonAim::State state;
    MM3D::StickControls::ShoulderInput fire;
    bool step(PlusMemory& m,Context& c,U index,U pc,GyroAim* gyro=nullptr){
        namespace a=MM3D::FirstPersonAim;
        if(index>=a::Sites.size() || a::Sites[index].retail!=pc)return false;
        auto& r=c.r;
        if(index>=a::LookStickIdle){
            // Only these two BLs query both sticks. Leave the shared
            // movement and menu direction routine unchanged.
            const auto directions=m.Read(r[0]+8);
            if(!directions)return false;
            r[0]=!(*directions & 0xff000000u);
            r[14]=pc+4;
        }else if(index>=a::LookInputY){
            U pad=r[index>=a::ZoomInputY?1:0];
            if(!m.Mapped(pad,0x60))return false;
            c.fp[0]=a::ReadAimAxis(index,r,[&](U at){return m.Read(at).value_or(0);});
        }else{
            std::array<U,16> regs{};
            std::copy_n(r,15,regs.begin());regs[15]=pc+4;
            using namespace std::chrono;
            const auto us=duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
            state.Apply(index,regs,c.fp,us,a::mouse_enabled.load());
            const bool zoom=index==a::ZoomPitch || index==a::ZoomYaw;
            if(gyro && (zoom || index==a::StickPitch || index==a::StickYaw)){
                const unsigned axis=(index==a::StickPitch || index==a::ZoomPitch)?0:1;
                if(!axis)gyro->begin(regs[4],us,zoom?std::bit_cast<float>(c.fp[17])/300.f:1.f);
                const auto turn=gyro->take(axis);
                if(turn && zoom){
                    auto& angle=c.fp[1-axis];
                    angle=std::bit_cast<U>(std::bit_cast<float>(angle)+float(turn));
                }else if(turn){
                    regs[0]+=U(turn);
                    state.adjusted_turn=true;
                }
            }
            r[0]=regs[0];
            if(index==a::IdleBranch)c.continuation=regs[15];
        }
        return true;
    }
    void shoulder(PlusMemory& m,std::array<U,4>& pad,bool playing,U& shortcut){
        namespace s=MM3D::StickControls;
        if(!playing || !s::shoulder_fire){fire={};return;}
        if(!(pad[0]&s::RButton) && !fire.consumed && !fire.previous)return;
        U root=m.Read(0x72f5c0).value_or(0);
        U play=root?m.Read(root+0x16c).value_or(0):0;
        if(!play || (m.Read(play+0x13c).value_or(0)&65535)!=0x402){fire={};return;}
        auto target=s::AimButton(m,play,bool(fire.previous));
        U captured=fire.consumed | (target?pad[1]&s::RButton:0);
        U contact=0;
        fire.Route(target,captured,pad[0],pad[1],pad[2],contact);
        if(!shortcut && (contact&3))shortcut=touchSample(292,(contact&1)?28:212,true);
    }
};
}
