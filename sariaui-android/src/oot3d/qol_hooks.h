// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to SariaUI-v1.0.0. Project revision 2026-12-30.
#pragma once
#include "recomp_guard.h"
#include "oot3d/qol.h"
#include "oot3d/hud_fade.h"
#include "oot3d/pause_menu.h"
#include "oot3d/manual_ground_jump.h"

namespace OOT3D::QOL {
using TitleScreen::U32;
constexpr U32 FirstSVC=0xfff1a0,LadderAction=0x4be20c,StoneKill=0x374428;
// USA Rev 1. Hook the native request and speed calculation directly.
constexpr std::array<TitleScreen::Site,6> Sites{{
    {0x267e00,0xe59f034c,0xe1d004bc}, // Navi's unsolicited reminder branch.
    {0x4be328,0xed800a10,0xe1d603f8}, // Climb animation's freshly computed speed.
    {0x471754,0xebfc0f48,0xe28dd00c}, // Low-health beep, pulsing gain.
    {0x471778,0xebfc0f3f,0xe28dd00c}, // Low-health beep, initial gain.
    {0x3cb2dc,0xe5960710,0xe59f10b8}, // Automatic look after placing a Bombchu.
    {0x24be0c,0xe28dd018,0xe8bd81f0}, // Tutorial stone: initialized, entering its epilogue.
}};
inline U32 Instruction(U32 pc,U32 word) {
    for(unsigned i=0;i<Sites.size();++i)
        if(pc==Sites[i].pc && word==Sites[i].instruction)return 0xef000000|(FirstSVC+i);
    return word;
}
template<class M> bool CodeMatches(M& m) {
    for(const auto& s:Sites)
        if(m.Read(s.pc)!=s.instruction || m.Read(s.pc+4)!=s.following)return false;
    // Use the game's normal actor removal: disable update/draw/targeting,
    // retain its destructor, and let the actor manager release resources.
    
    if (!RecompGuard::matches(m, StoneKill, 7, 0x1f9b3164b98faef2ULL)) return false;
    return m.Read(0x268154)==0x587958 && m.Read(0x267f8c)==0xe1c5a9bc &&
        m.Read(0x267f90)==0xe1a01007 && m.Read(0x4c11ec)==LadderAction &&
        m.Read(LadderAction)==0xe92d4ff0 && m.Read(LadderAction+4)==0xe1a04000 &&
        m.Read(0x4717d0)==0x010004a0 && m.Read(0x3cb2d4)==0xe35000da &&
        m.Read(0x3cb35c)==0xecbd8b04 &&
        m.Read(0x50cd84+0x1d9*32+20)==0x526438 &&
        m.Read(0x526438)==0x601d9 && m.Read(0x526438+8)==0x194 &&
        m.Read(0x526438+16)==0x24bd08 && m.Read(0x526438+20)==0x24be24;
}
template<class M> bool ClimbCodeMatches(M& m) {
    const auto& site=Sites[1];
    return m.Read(site.pc)==site.instruction && m.Read(site.pc+4)==site.following &&
        m.Read(0x4c11ec)==LadderAction && m.Read(LadderAction)==0xe92d4ff0 &&
        m.Read(LadderAction+4)==0xe1a04000;
}
template<class M> bool HookCodeMatches(M& m,U32 pc) {
    // Randomizer can replace the unrelated Navi-following instruction at
    // 0x267e04; that must not disable a still-intact native climbing action.
    return pc==Sites[1].pc ? ClimbCodeMatches(m) : CodeMatches(m);
}
template<class M> bool Climbing(M& m,U32 player) {
    if(!TitleScreen::Pointer(player,0x2a4c) || m.Read(player+0x1708)!=LadderAction)return false;
    const auto mode=m.Read(player+0x2234),step=m.Read(player+0x2238);
    // All surfaces handled by the native climbing action, including vines.
    // Negative steps are mounting/dismounting animations, not climbing.
    return mode && step && (*step&0xffff)<=1;
}
template<class M> bool Gameplay(M& m,U32 play) {
    return HUDFade::GameplayReady(m,play) && !PauseMenu::Active(m) &&
        m.Read(PauseMenu::UI+0x20)==0;
}
template<class M> void Poll(M& m,U32 buttons,bool live,std::int64_t now) {
    if constexpr(LegacyClimbAcceleration) {
        const U32 play=m.Read(PauseMenu::UI+0xc).value_or(0);
        U32 player=0;
        const bool eligible=fast_ladder.load() && live && !(buttons&(4|8)) &&
            ClimbCodeMatches(m) && Gameplay(m,play) &&
            Climbing(m,player=m.Read(play+0x43c).value_or(0));
        taps.Poll((buttons&2)!=0,eligible,player,now);
    } // Stock B on Android.
}
// A climbing stick can point up/down or across vines. Ignore drift;
// the guest, not HID, still decides whether the requested stride is possible.
constexpr bool ClimbDirection(std::int32_t x,std::int32_t y) {
    return x>30 || x< -30 || y>30 || y< -30;
}
template<class M> bool HopGameplay(M& m,U32 play,U32 player) {
    // A valid climb need not have the narrower on-foot HUD mode used by
    // ground jumps; keep the established climb gameplay gate.
    if(!Climbing(m,player) || !Gameplay(m,play) || m.Read(PauseMenu::UI+0xc)!=play ||
       SaveMenu::Active(m) || Ocarina::State(m)!=0 ||
       m.Read(play+0x43c)!=player || m.Read(play+GroundJump::LivePlayer)!=player ||
       (m.Read(player).value_or(~0u)&0xffffu)!=0u)return false;
    const auto health=m.Read(GroundJump::Save+0x44),cutscene=m.Read(play+0x22a0);
    const auto flags=m.Read(player+0x1710);
    return health && std::bit_cast<std::int16_t>(std::uint16_t(*health))>0 &&
        cutscene && (*cutscene&0xffu)==0 && flags && (*flags&GroundJump::SwimmingFlag)==0;
}
template<class M> void FilterClimbHop(M& m,U32& buttons,std::int32_t x,std::int32_t y,
                                    bool live,std::int64_t now) {
    U32 play=0,player=0;
    bool eligible=false;
    if(climb_hop.load() && live && ClimbDirection(x,y) && !(buttons&(4|8))) {
        play=m.Read(PauseMenu::UI+0xc).value_or(0);
        if(TitleScreen::Pointer(play,0x440)) {
            player=m.Read(play+0x43c).value_or(0);
            // Do not walk code sentinels on ordinary running polls.
            eligible=HopGameplay(m,play,player) && ClimbCodeMatches(m);
        }
    }
    climb_hop_input.Filter(buttons,eligible,live,player,play,now);
}
template<class M,class R> void Handle(M& m,R& r,U32 speed,unsigned site,std::int64_t now) {
    if(site==5) {
        // Never cancel the shared Actor_Spawn routine. This actor-specific
        // epilogue runs only after collision/skeleton initialization finishes.
        // Native adult-Link initialization already uses this same kill routine.
        r[13]+=0x18; // Displaced ADD sp,sp,#0x18.
        if(hide_sheikah_stones.load() && TitleScreen::Pointer(r[4],0x3f4) &&
           (m.Read(r[4]).value_or(0)&0xffff)==0x1d9) {
            r[0]=r[4];r[14]=Sites[5].pc+4;r[15]=StoneKill;
        }
    } else if(site==0) {
        // Reached with no requested Navi dialogue and no focus actor. Preserve
        // targeting/scripted dialogue; skip timed and long-play reminders.
        if(disable_navi.load())r[15]=0x267f8c;
        else r[0]=m.Read(0x268154).value_or(0);
    } else if(site==1) {
        const float native=std::bit_cast<float>(speed);
        if constexpr(LegacyClimbAcceleration) {
            if(taps.Ready(r[4],now) && Climbing(m,r[4]) && Gameplay(m,r[10]) &&
               std::isfinite(native) && std::abs(native)<=4.f) {
                const bool boost=taps.Boost(r[4],now);
                // Desktop's existing MM-style B acceleration is unchanged.
                const float base=std::copysign(std::min(std::abs(native),3.f),native);
                speed=std::bit_cast<U32>(base*((boost && (r[7]!=0 || r[8]!=0))?2.f:1.f));
            } else taps.Clear();
        }
        const int percent=climb_speed_percent.load(std::memory_order_relaxed);
        if(percent!=100 && (r[7]!=0 || r[8]!=0) && std::isfinite(native) &&
           std::abs(native)>0.f && std::abs(native)<=4.f && HopGameplay(m,r[10],r[4])) {
            // The native climb action computes a fresh signed playback rate each
            // stride. Scaling it here preserves direction and the native collision test.
            speed=std::bit_cast<U32>(native*(percent/100.f));
        }
        // Use the stock climbing store for either native direction axis.
        // Preserve the native sign and the chosen axis. A nonzero HID stick
        // cannot force a stride if native collision/animation rejected it.
        if(climb_hop_input.Ready(r[4],r[10],now)) {
            if((r[7]!=0 || r[8]!=0) && HopGameplay(m,r[10],r[4]) && std::isfinite(native) &&
               std::abs(native)>0.f && std::abs(native)<=4.f) {
                if(climb_hop_input.Boost(r[4],r[10],now)) {
                    const float hop=std::copysign(std::min(std::abs(native)*4.f,12.f),native);
                    const float current=std::bit_cast<float>(speed);
                    if(std::abs(hop)>std::abs(current))speed=std::bit_cast<U32>(hop);
                }
            } else climb_hop_input.Cancel();
        }
        m.Write(r[0]+0x40,speed);
    } else if(site<4) {
        if(!disable_heart_beep.load()) {
            r[14]=Sites[site].pc+4;r[15]=0x37547c;
        }
        // Skipping only the sound call leaves the heartbeat visuals intact.
    } else if(site==4) {
        // Reached only after releasing actor 0xda. Skip the automatic look
        // setup, including its camera easing fields, through the native epilogue.
        // Ordinary bomb placement and manually requested first person are separate.
        if(no_bombchu_first_person.load())r[15]=0x3cb35c;
        else r[0]=m.Read(r[6]+0x710).value_or(0);
    }
}
}
