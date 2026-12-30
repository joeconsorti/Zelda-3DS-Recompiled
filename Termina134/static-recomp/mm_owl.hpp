// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/plus_memory.hpp"
#include "mm3d/owl_sword.h"
#include "mm3d/classic_saving.h"
#include "mm3d/death_penalties.h"
namespace saria::port {
// Only the effect table and the three function pointers consumed by
// OwlSword differ on retail US 1.1. Translate just those locations.
struct OwlMemory:PlusMemory {
    static constexpr U idle=0x58da44,intro=0x43fb78,activate=0x30e7b8;
    U actor;
    std::optional<U> Read(U at)const{
        if(at>=0x626c3c && at<0x626c3c+10*4)return PlusMemory::Read(at+32);
        auto value=PlusMemory::Read(at);
        if(at==actor+0x268){
            if(value==idle)return MM3D::OwlSword::Idle;
            if(value==intro)return MM3D::OwlIntro::Intro;
        }
        return value;
    }
    void Write(U at,U value){
        if(at==actor+0x268 && value==MM3D::OwlSword::Activate)value=activate;
        PlusMemory::Write(at,value);
    }
    bool feather() {return MM3D::OwlSword::FeatherBlocked(*this,actor,MM3D::ClassicSaving::enabled);}
    bool locked() {return MM3D::OwlSword::Locked(*this,actor);}
    void update(){MM3D::OwlSword::Update(*this,actor);}
};
}
