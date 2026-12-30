// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "saves.hpp"
#include "oot3d/manual_ground_jump.h"
namespace saria::port {
// A file launch may arm a single restore. Room changes, warps and deaths
// never arm it. Keep the original on-disk file and its checksum untouched.
struct ResumeHere {
    using Position=Saves::Position;
    static constexpr U entranceTable=0x543bb8,save=0x587958;
    Position pending{};
    Wide expires{};
    template<class M> static bool matches(M& m,const Position& point){
        if(!point.valid())return false;
        // Day/night and age select adjacent records of the same entrance.
        for(U i=0;i!=4;++i)
            if((m.Read(entranceTable+4*(point.entrance+i)).value_or(~0u)&255)!=point.scene)return false;
        return true;
    }
    template<class App,class M> void arm(App& app,M& m,U index){
        *this={};
        app.saves.location={};
        if(!Saves::resumeHere.load() || index>=3)return;
        // MasterQuest::FirstSVC+1 folds both quest modes into the same
        // three file slots. The mode byte is covered by the file tag.
        U slot=index;
        const auto* data=app.ram.at(0x55bec0+slot*0x15c4,5340);
        auto pos=app.saves.position(slot,data);
        if(!matches(m,pos))return;
        pending=pos;
        expires=app.displayTicks+60*20;
    }
    template<class App,class M> void poll(App& app,M& m){
        auto& last=app.saves.location;
        if(!Saves::resumeHere.load()){last={};*this={};return;}
        U play=app.ram.get(0x5043e0);
        U age=app.ram.get(save+4),file=app.ram.get(save+0x14dc);
        U slot=file;
        bool world=play && app.ram.at(play,0x20b0) && (app.ram.get(play+0x100)&255)==3 &&
                   app.ram.get(play+0x438)==play;
        if(expires){
            // Only the pre-scene entrance selector is safe. The game then
            // initializes collision, camera and player together at that spawn.
            // Consume even a missed request once the world exists.
            if(world || app.displayTicks>expires || file>=3 || slot!=pending.slot || age!=pending.age){
                *this={};
            }else if(!app.ram.get(save+8) && app.ram.get(save)!=~0u){
                if(matches(m,pending))m.Write(save,pending.entrance);
                *this={};
            }
        }
        if(!world || file>=3){last={};return;}
        U actor=app.ram.get(play+0x20ac),scene=app.ram.get(play+0x104)&65535;
        if(!actor||!app.ram.at(actor,0x2a4c)||app.ram.get(play+0x43c)!=actor){last={};return;}
        // The player is persistent across rooms and can carry room -1.
        U room=app.ram.get(play+0x4c30)&255;
        U entrance=app.ram.get(save);
        if(last.scene!=scene || last.entrance!=entrance || last.room!=room || last.slot!=slot || last.age!=age)last={};
        if(!OOT3D::GroundJump::Gameplay(m,play))return; // Retain entrance while saving.
        last={};
        if((app.ram.get(play+0x22a0)&255) || !(app.ram.get(save+0x44)&65535))return;
        // Keep the v1 record layout for existing saves. New records leave
        // the old transform fields zero. Never apply them to a live actor.
        Position here{};
        here.slot=slot;here.age=age;here.entrance=entrance;here.scene=scene;here.room=room;
        if(matches(m,here))last=here;
    }
};
}
