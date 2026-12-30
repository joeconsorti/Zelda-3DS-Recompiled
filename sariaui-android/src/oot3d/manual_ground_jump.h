// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include "oot3d/hud_fade.h"
#include "oot3d/item_equip_input.h"
#include "oot3d/manual_ground_jump_state.h"
#include "oot3d/ocarina_input.h"

namespace OOT3D::GroundJump {
using TitleScreen::U32;
constexpr U32 Button=1u<<10;
constexpr U32 SetAction=0x36055c, LeaveGround=0x36b0fc, Launch=0x34b3dc, AirAction=0x4bba4c;
constexpr U32 ShortJump=0x95, ForwardJump=0x6b, JumpVoice=0x010004ff;
// Native gravity subtracts 2/3 before each step. The old manual jump
// peaked at 30.4154 units. 11 * 7.733 - 44 = 41.063 (+35%).
constexpr float VerticalSpeed=7.733f;
constexpr U32 Save=0x587958, LivePlayer=0x20ac, SwimmingFlag=1u<<27;
// Three locomotion actions and standing idle.
constexpr std::array<U32,4> OrdinaryActions{0x4ba378,0x4a279c,0x4a34d0,0x4ba538};

// US Rev 1. Match the ordinary ledge branch specifically. The nearby
// obstacle jump calls the same helper with a different voice and action.
template<class M> bool CodeMatches(M& m) {
    return m.Read(0x449a0c)==Save && m.Read(0x447348)==0x55bec0u &&
        m.Read(0x1cfbb4)==0xeb064268 && m.Read(0x1cfbc0)==0xeb066d4d &&
        m.Read(0x1cfdd0)==0xc3a0106b && m.Read(0x1cfdd8)==0xe3a01095 &&
        m.Read(0x1cfea8)==0xeb05ed4b && m.Read(0x1cfeac)==0xe1c6a3b8 &&
        m.Read(0x1d021c)==JumpVoice && m.Read(Launch)==0xe92d41f0;
}

// 0x1cfda0 compares the signed, wrapped difference between movement
// and facing. A quick forward jump has its own matching landing clip.
template<class M> U32 Takeoff(M& m,U32 player) {
    const auto move=m.Read(player+0x2220),shape=m.Read(player+0xbc);
    if(!move || !shape)return ShortJump;
    const auto angle=std::bit_cast<std::int16_t>(std::uint16_t(*move-(*shape>>16)));
    const float speed=std::bit_cast<float>(m.Read(player+0x221c).value_or(0));
    return angle>-0x1000 && angle<0x1000 && speed>4.f ? ForwardJump : ShortJump;
}

template<class M> bool Gameplay(M& m,U32 play) {
    return HUDFade::GameplayReady(m,play) && !PauseMenu::Active(m) && !SaveMenu::Active(m) &&
        m.Read(PauseMenu::UI+0xc)==play && m.Read(PauseMenu::UI+0x20)==0u &&
        m.Read(HUDFade::Main+0x34)==2u && Ocarina::State(m)==0 &&
        m.Read(Save+0x14e4)==0u;
}
template<class M> bool Swimming(M& m,U32 play) {
    if(!TitleScreen::Pointer(play,LivePlayer+4))return false;
    const U32 player=m.Read(play+LivePlayer).value_or(0);
    return TitleScreen::Pointer(player,0x2a4c) &&
           (m.Read(player+0x1710).value_or(0)&SwimmingFlag)!=0;
}
template<class M> bool ReservesX(M& m) {
    if(!SlotEnabled())return false;
    const U32 play=m.Read(PauseMenu::UI+0xc).value_or(0);
    return Gameplay(m,play) && !Swimming(m,play);
}
template<class M> bool Eligible(M& m,U32 play,U32 player) {
    if(!Gameplay(m,play) || !TitleScreen::Pointer(player,0x2a4c) ||
       m.Read(play+LivePlayer)!=player || m.Read(play+0x43c)!=player ||
       (m.Read(player).value_or(~0u)&0xffffu)!=0u)return false;
    const auto health=m.Read(Save+0x44),cutscene=m.Read(play+0x22a0),contact=m.Read(player+0x90);
    const auto flags=m.Read(player+0x1710),flags2=m.Read(player+0x1714),action=m.Read(player+0x1708);
    const auto carry=m.Read(player+0x12bc),gear=m.Read(player+0x1a4);
    if(!health || std::bit_cast<std::int16_t>(std::uint16_t(*health))<=0 ||
       !cutscene || (*cutscene&0xffu) || !contact || (*contact&0x5u)!=1u ||
       !flags || (*flags&0x28b3ae30u) || !flags2 || (*flags2&0x40400u) ||
       !carry || (*carry&0xffu) || !gear || (*gear>>24)==1u || m.Read(player+0x1224)!=0u ||
       !action)return false;
    return std::find(OrdinaryActions.begin(),OrdinaryActions.end(),*action)!=OrdinaryActions.end();
}

class Input {
public:
    template<class M,class Revision>
    void Filter(M& m,U32& buttons,bool physical_x,bool live,bool cpu_jit,
                unsigned epoch,std::int64_t now, Revision&& hook_matches) {
        const bool first=physical_x && !previous_down;
        previous_down=physical_x;
        // Clear all title-local state on frontend/session discontinuity.
        if(epoch!=epoch_ || now<last) {
            Clear(); airborne=0;checked=false;epoch_=epoch;
            supported.store(false,std::memory_order_relaxed);
        }
        last=now;
        if(!physical_x)swallowed=false;
        const bool on=enabled.load(std::memory_order_relaxed) && live && cpu_jit;
        if(!on) {
            if(checked)supported.store(false,std::memory_order_relaxed);
            checked=false;
            airborne=0;
            Clear();
        } else {
            const U32 play=m.Read(PauseMenu::UI+0xc).value_or(0);
            if(!TitleScreen::Pointer(play,0x7f28)) {
                checked=false;
                supported.store(false,std::memory_order_relaxed);
            } else if(!checked) {
                checked=true;
                supported.store(hook_matches() && CodeMatches(m),std::memory_order_relaxed);
            }
            const bool gameplay=ReservesX(m);
            const bool equipping=SlotEnabled() && ItemEquip::Ready(m) && Ocarina::State(m)==0;
            const bool offered=(buttons&Button)!=0; // Climb hop already saw/possibly consumed physical X.
            if(physical_x && (gameplay || equipping))swallowed=true;
            if(!gameplay || (buttons&0x30eu) || (request && (play!=owner || now<time || now-time>Window))) {
                Clear();
            } else if(first && offered) {
                const U32 player=m.Read(play+LivePlayer).value_or(0);
                if(Eligible(m,play,player)) {
                    request=player;owner=play;time=now;
                }
            }
        }
        if(swallowed)buttons&=~Button; // Hold never leaks into another button mode.
    }
    template<class M> bool Consume(M& m,U32 player,U32 play,std::int64_t now) {
        const U32 next=request;
        request=0;
        return next && SlotEnabled() && player==next && play==owner &&
               now>=time && now-time<=Window && Eligible(m,play,player) && CodeMatches(m);
    }
    template<class M> void Begin(M& m,U32 player,U32 play) {
        const float speed=std::bit_cast<float>(m.Read(player+0x6c).value_or(0));
        launchSpeed=speed>0.f && speed<=12.f ? speed : 0.f;
        // Carry the actual displacement (including a customized dash)
        // into the normal air movement controller.
        if(launchSpeed && m.Read(player+0x1708)==OrdinaryActions[0])
            m.Write(player+0x221c,std::bit_cast<U32>(launchSpeed));
        airborne=player;
        scene=play;
    }
    template<class M> void Carry(M& m,U32 player,U32 play) {
        if(!airborne)return;
        if(player!=airborne || play!=scene || !SlotEnabled() || m.Read(play+LivePlayer)!=player ||
           m.Read(player+0x1708)!=AirAction || (m.Read(player+0x90).value_or(1)&1) ||
           m.Read(player+0x1224)!=0u || Swimming(m,play) || (m.Read(play+0x22a0).value_or(1)&255)) {
            airborne=0;
            return;
        }
        // Preserve a running takeoff through passive air drag. A wall,
        // braking or a significant speed change releases control to the game.
        if(launchSpeed>0.f) {
            const float speed=std::bit_cast<float>(m.Read(player+0x221c).value_or(0));
            const float drag=launchSpeed-speed;
            if((m.Read(player+0x90).value_or(0)&0xc) || !(speed>0 && drag>=0 && drag<=0.068f))
                launchSpeed=0;
            else if(drag>0)m.Write(player+0x221c,std::bit_cast<U32>(launchSpeed));
        }
    }
private:
    float launchSpeed=0;
    U32 airborne=0,scene=0;
    static constexpr std::int64_t Window=120000;
    unsigned epoch_=0;
    bool previous_down=false,swallowed=false,checked=false;
    U32 request=0,owner=0;
    std::int64_t time=0,last=0;
    void Clear() {request=0;owner=0;}
};
inline Input input;
} // namespace OOT3D::GroundJump
