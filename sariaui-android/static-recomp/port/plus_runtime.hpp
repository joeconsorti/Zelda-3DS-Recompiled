// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "plus_sites.hpp"
#include "reveal_clock.hpp"
#include "render/actor_visibility.hpp"
#include "render/flare.hpp"
#include "oot3d/pause_input.h"
#include "oot3d/control_swap.h"
#include "platform.hpp"
#include "plus_presentation.hpp"
#include "plus_pointer.hpp"
#include "resume_here.hpp"

namespace saria::port {
// Only the game thread enters these handlers. Keep all control-flow changes
// inside the statically compiled entry table, including collision callbacks.
struct PlusRuntime {
    RevealClock reveal;
    ResumeHere resume;
    PlusPresentation ui;
    OOT3D::OrbitCamera::Hook orbit;
    OOT3D::DialogueCamera::Hook dialogue;
    OOT3D::Shops::UpdateHook shops;
    OOT3D::ArrowCycle::Hook arrows;
    OOT3D::HeartPulse::Hook pulse;
    OOT3D::DPad::BootsHook boots;
    OOT3D::PauseMenu::MenuInput tabs;
    OOT3D::ControlSwap::Input menuKeys;
    U previous{},tabTouch{};
    Wide inventoryDeadline{},tabReleaseDeadline{};
    bool inventoryClosing{};
    U reset{~0u};
    static std::int64_t time(const Platform& app){return app.displayTicks*1000000/60;}
    void poll(Platform& app,std::array<U,4>& sample,U generation){
        using namespace OOT3D;
        PlusMemory m{app.ram};
        resume.poll(app,m);
        constexpr U msg=0x5c1878;
        if(RevealClock::mode.load()){
            const U engine=m.Read(msg+0xeb4).value_or(0)&255;
            const U play=m.Read(msg+8).value_or(0);
            if(m.Read(msg)==0x4ed0a0 && (m.Read(msg+0xf38).value_or(0)&255)==4 &&
               engine>=2 && engine<=4 && !(m.Read(msg+0xec4).value_or(~0u)&0xff0000) &&
               play && !(m.Read(play+0x18).value_or(~0u)&3) && !PauseMenu::Active(m))
                reveal.update(m,msg+0xed4,m.Read(msg+0xf40).value_or(0),app.displayTicks,1.f);
            else reveal={};
        }
        U& buttons=sample[0];
        const auto now=time(app);
        const int x=int16_t(sample[3]),y=int16_t(sample[3]>>16);
        const U triggers=(buttons>>12)&3;
        buttons&=~0x3000u;
        if(reset!=generation){
            reset=generation;
            inventoryDeadline=tabReleaseDeadline=0;
            previous=0;tabs={};menuKeys={};tabTouch=0;
            DPad::input={};ItemEquip::input={};ItemUse::input={};
            ArrowCycle::input={};++Interpolation::generation;SwimBurst::input={};
            GroundJump::input={};Ocarina::input={};Shops::navigation_input={};
            QOL::Reset();++OrbitCamera::reset_epoch;
        }
        Interpolation::guest_frames=app.submitted;
        const auto epoch=Interpolation::generation.load();
        const U shop=(x>30?16:x< -30?32:0)|(y>30?64:y< -30?128:0);
        // Start reopens the last inventory page, Select opens Save. Keep
        // physical Start for the title, file selector and instrument.
        const U play=m.Read(PauseMenu::UI+0xc).value_or(0);
        const bool playing=m.Read(DPad::Save+0x14e4)==0u && TitleScreen::Pointer(play,0x104) &&
            (m.Read(play+0x100).value_or(0)&255)==3;
        const bool normal=Ocarina::State(m)==0;
        menuKeys.Filter(buttons,playing,!normal);
        tabTouch=tabs.Filter(m,buttons,true)?touchSample(tabs.touch_x,216,true):0;
        using Target=PauseMenu::MenuInput::Target;
        if(tabTouch){
            // Native cards commit on release. Send one contact for both
            // START and L/R. Filter still consumes the physical hold.
            if(tabs.target==Target::OpenLast || tabs.target==Target::Close){
                inventoryClosing=tabs.target==Target::Close;
                inventoryDeadline=app.displayTicks+(inventoryClosing?18:8);
            }else{
                // Deliver the corresponding release before the next paced frame.
                tabReleaseDeadline=app.displayTicks+1;
            }
            tabs.Cancel();
        }else if(tabs.pause_tabs && (buttons&~previous&PauseMenu::MenuInput::B)){
            inventoryClosing=true;
            inventoryDeadline=app.displayTicks+18;
        }
        DPad::input.Filter(m,buttons,true,now,shop);
        Ocarina::input.Filter(m,buttons,true,triggers);
        const bool pressed=(buttons&GroundJump::Button)!=0;
        SwimBurst::input.Filter(m,buttons,true,epoch,now);
        QOL::FilterClimbHop(m,buttons,x,y,true,now);
        GroundJump::input.Filter(m,buttons,pressed,true,true,epoch,now,[&]{return ArrowCycle::CodeMatches(m);});
        ArrowCycle::input.Poll(m,buttons,normal,now);
        ItemEquip::input.Poll(m,triggers,buttons,true,now);
        ItemUse::input.Poll(m,triggers,buttons,normal,now);
        QOL::Poll(m,buttons,true,now);
        RollDash::input.Poll(m,buttons,x,y,true,epoch,now);
        // The orbit camera yields control to the game for look, weapon
        // sights and the transition into first person. Sample after the
        // shortcut filters so aiming cannot inadvertently trigger a shortcut.
        const bool aiming=playing && normal && !menuPage() &&
            Camera::FirstPersonView(m,play+0x188);
        AimInput::apply(sample,aiming,OrbitCamera::stick_x.load(),OrbitCamera::stick_y.load(),
                        OrbitCamera::ConfiguredInvertX(),OrbitCamera::ConfiguredInvertY(),app.gyro,play);
        sample[1]=buttons&~previous;sample[2]=previous&~buttons;previous=buttons;
    }
    Status call(Platform& app,Context& c,U id,U pc){
        using namespace OOT3D;
        if(id==0xfff605 && pc==0x2d98dc){
            // The zero flag is a forced effect (independent of the sun).
            if(!app.ram.get(c.r[13]+0xd4)){
                c.r[0]=app.ram.get(c.r[1]+0x24);
                return ok;
            }
            U point=app.ram.get(c.r[1]+0x14);
            U clock=app.ram.get(0x587958+0xc)&65535;
            if(!flare::daytime(clock) || !flare::onScreen(point))point=flare::invalid;
            app.frame.flarePoint=point;
            c.r[0]=flare::nearby(point,flare::visibleAt.load(std::memory_order_relaxed))?0xffffffu:0u;
            return ok;
        }
        if(id==0xfff604 && pc==0x461a00){
            const U actor=c.r[4],play=app.ram.get(0x5043e0);
            c.fp[1]=app.ram.get(actor+0xf8);
            visibility::drawBounds(app.ram,actor,play?app.ram.get(play+0x20ac):0,0x28,0xec,
                                   c.fp[1],c.fp[0],c.fp[2]);
            return ok;
        }
        PlusMemory m{app.ram};
        std::array<U,16> r{};
        std::array<U,64> fp{};
        std::copy_n(c.r,15,r.begin());r[15]=pc+4;
        std::copy_n(c.fp,32,fp.begin());
        U flags=c.flags|c.extra_flags,fpscr=c.fp_mode|c.fp_flags;
        const auto now=time(app);
        const auto frame=app.submitted;
        auto range=[id](U start,size_t size){return id>=start && id-start<size;};
        if(id==OrbitCamera::FirstSVC)orbit.Begin(m,r,frame);
        else if(id==OrbitCamera::FirstSVC+1)orbit.Finish(m,r,&fp,&flags,&fpscr);
        else if(range(Camera::FirstSVC,Camera::Sites.size())){
            const U view=r[4];
            const bool live=OrbitCamera::GameplayLens(m,view)||orbit.DoorStartLens(m,view)||orbit.SaveQuitLens(m,view);
            const float lens=live?orbit.GameplayFov(m,view):std::bit_cast<float>(fp[16]);
            orbit.RememberSaveView(m,view,lens);
            Camera::Handle(m,view,fp,Camera::ConfiguredFov(),live,lens);
        }else if(range(DialogueCamera::FirstSVC,DialogueCamera::Sites.size())){
            switch(id-DialogueCamera::FirstSVC){
            case 0:dialogue.Projection(m,r,fp,frame,now,&orbit);break;
            case 1:dialogue.LookAt(m,r,frame);break;
            case 2:dialogue.NativeEntry(m,r,frame);break;
            case 3:dialogue.NativeParameters(m,r,fp);break;
            case 4:dialogue.NativeLens(m,r,fp);break;
            case 5:dialogue.NativeSide(m,r,fp);break;
            case 6:dialogue.NativeRadius(m,r,fp);break;
            case 7:dialogue.FixedIndoorZoom(m,r,fp);break;
            }
        }else if(id==DPad::FirstSVC)boots.Handle(m,r,now);
        else if(id==DPad::AcceptedSVC)DPad::AcceptAction(m,r);
        else if(id==DPad::UpdateSVC)DPad::BeginUpdate(m,r);
        else if(range(DPad::FirstSVC+1,DPad::ActionSites.size()))DPad::HandleAction(m,r,id-DPad::FirstSVC-1,now);
        else if(range(ItemEquip::FirstSVC,ItemEquip::Sites.size()))ItemEquip::input.Handle(m,r,id-ItemEquip::FirstSVC,now);
        else if(range(ItemUse::FirstSVC,ItemUse::Sites.size()))ItemUse::input.Handle(m,r,id-ItemUse::FirstSVC,now);
        else if(id==ArrowCycle::SVC)arrows.Handle(m,r,fp,flags,fpscr,now);
        else if(id==SwimBurst::SVC)SwimBurst::Handle(m,r,fp,SwimBurst::input,now);
        else if(id==HeartPulse::FirstSVC)pulse.Handle(m,r,now);
        else if(range(Shops::FirstSVC,Shops::Sites.size()))shops.Handle(m,r,fp,flags,fpscr,id-Shops::FirstSVC);
        else if(range(RollDash::FirstSVC,RollDash::Sites.size()))RollDash::Handle(m,r,fp,id-RollDash::FirstSVC,RollDash::input,true);
        else if(range(QOL::FirstSVC,QOL::Sites.size()))QOL::Handle(m,r,fp[0],id-QOL::FirstSVC,now);
        else if(range(Rumble::FirstSVC,Rumble::Sites.size()))Rumble::Handle(m,r,id-Rumble::FirstSVC,fp[0]);
        else if(range(Difficulty::FirstSVC,Difficulty::Sites.size()))Difficulty::Handle(m,r,id-Difficulty::FirstSVC);
        else if(range(ActorDrawDistance::FirstSVC,ActorDrawDistance::Sites.size()))ActorDrawDistance::Handle(m,r,fp,id-ActorDrawDistance::FirstSVC);
        else {
            bool handled=true;
            ui.dispatch(id,m,{r,fp,flags,fpscr},now,handled);
            if(handled && id==MasterQuest::FirstSVC+3 && pc==0x43108c && r[15]==0x44735c)
                resume.arm(app,m,r[1]);
            if(!handled)return host_failure;
        }
        std::copy_n(r.begin(),15,c.r);std::copy_n(fp.begin(),32,c.fp);
        c.flags=flags&0xf0000000;c.extra_flags=flags&0x080f0000;
        c.fp_mode=fpscr&0x03c00000;c.fp_flags=fpscr&0xf0000000;
        if(r[15]==pc+4)return ok;
        c.missing_target=r[15];
        return branch_request;
    }
};
inline thread_local PlusRuntime plus;
}
