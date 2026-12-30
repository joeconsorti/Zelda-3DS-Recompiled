// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include "oot3d/manual_ground_jump.h"

namespace OOT3D::SwimBurst {
using TitleScreen::U32;
#if defined(__ANDROID__)
inline std::atomic<bool> enabled{true};
#else
inline std::atomic<bool> enabled{false};
#endif
constexpr U32 SVC=0xfff1aa, Button=GroundJump::Button;
// The zeldaret USA map has each of these routine boundaries; the typed
// TriAevum inventory identifies the swimming action and both velocity helpers.
// Before using a stock image, additionally require its actual ARM BL graph.
constexpr U32 Step=0x2dd714, SwimHelper=0x34ad70, SwimHelperEnd=0x34ae40;
constexpr U32 Buoyancy=0x34b17c, Surface=0x4bee78, SurfaceEnd=0x4bf154;
constexpr U32 Forward=0x4a3344, ForwardEnd=0x4a34d0, XzSpeed=0x221c;
constexpr U32 OtherActionButtons=0x0b0fu;
constexpr std::int64_t Duration=320000, ReuseDelay=530000;
constexpr float MovingThreshold=1.5f, MovingMultiplier=1.75f;
constexpr float StockRange=8.5f, MovingSpeedCap=12.f, MovingStepCap=12.f;

constexpr U32 BranchTarget(U32 pc,U32 word) {
    const U32 offset=word&0xffffffu;
    return pc+8+(offset<<2)-(offset&0x800000u?0x04000000u:0u);
}
constexpr bool Calls(U32 pc,U32 word,U32 target) {
    return (word>>28)!=15u && (word&0x0f000000u)==0x0b000000u &&
           BranchTarget(pc,word)==target;
}
// This helper's only Math_AsymStepToF BL is the native horizontal stroke
// acceleration. Replay BL exactly (including LR); vertical speed and yaw are
// native and handled separately. The specific BL location is verified in
// stock title memory rather than projected between builds or regions.
inline U32 Instruction(U32 pc,U32 word) {
    if(pc>=SwimHelper && pc<SwimHelperEnd && !(pc&3u) && Calls(pc,word,Step))
        return (word&0xf0000000u)|0x0f000000u|SVC;
    return word;
}
template<class M> bool HasCall(M& m,U32 begin,U32 end,U32 target) {
    for(U32 pc=begin;pc<end;pc+=4)
        if(Calls(pc,m.Read(pc).value_or(0),target))return true;
    return false;
}
template<class M> bool CodeMatches(M& m) {
    if(m.Read(0x449a0c)!=GroundJump::Save || m.Read(0x447348)!=0x55bec0u)return false;
    unsigned sites=0;
    for(U32 pc=SwimHelper;pc<SwimHelperEnd;pc+=4)
        sites+=Calls(pc,m.Read(pc).value_or(0),Step);
    return sites==1 && HasCall(m,Surface,SurfaceEnd,SwimHelper) &&
        HasCall(m,Surface,SurfaceEnd,Buoyancy);
}
template<class M> bool Eligible(M& m,U32 play,U32 player) {
    if(!GroundJump::Gameplay(m,play) || !TitleScreen::Pointer(player,0x2a4c) ||
       m.Read(play+GroundJump::LivePlayer)!=player || m.Read(play+0x43c)!=player ||
       (m.Read(player).value_or(~0u)&0xffffu)!=0u)return false;
    const auto health=m.Read(GroundJump::Save+0x44),cutscene=m.Read(play+0x22a0);
    const auto flags=m.Read(player+0x1710),flags2=m.Read(player+0x1714);
    const auto contact=m.Read(player+0x90),gear=m.Read(player+0x1a4),depth=m.Read(player+0x88);
    const auto action=m.Read(player+0x1708);
    const U32 boots=gear.value_or(~0u)>>24;
    if(!health || std::bit_cast<std::int16_t>(std::uint16_t(*health))<=0 ||
       !cutscene || (*cutscene&0xffu) || !flags ||
       (*flags&0x2cb3ae30u)!=GroundJump::SwimmingFlag || !flags2 || (*flags2&0x40400u) ||
       !contact || (*contact&1u) || boots==1u || boots==4u || boots>5u || !depth ||
       m.Read(player+0x1224)!=0u || m.Read(player+0x16f8)!=0u || !action)return false;
    const float water=std::bit_cast<float>(*depth);
    return std::isfinite(water) && water>0.f && water<=90.f &&
        (*action==Surface || *action==Forward);
}
template<class M> bool ForwardMatches(M& m) {
    return HasCall(m,Forward,ForwardEnd,SwimHelper) && HasCall(m,Forward,ForwardEnd,Buoyancy);
}

// Emulated time and real X edges, not a repeat timer or injected button.
// Guest memory is only read here; SDL/Android mappings both reach the same HID path.
struct Input {
    template<class M> void Filter(M& m,U32& buttons,bool live,unsigned epoch,
                                  std::int64_t now) {
        const bool physical=(buttons&Button)!=0;
        bool press=physical && !previous;
        previous=physical;
        if(epoch!=epoch_ || now<last || !live) {
            active=false; reuse_after=0; press=false; epoch_=epoch;
        }
        last=now;
        if(!physical || !live)owned=false;
        if(!enabled.load(std::memory_order_relaxed) || !live || (buttons&OtherActionButtons)) {
            active=false;
        } else if(press) {
            const U32 play=m.Read(PauseMenu::UI+0xc).value_or(0);
            const U32 player=TitleScreen::Pointer(play,GroundJump::LivePlayer+4)
                ? m.Read(play+GroundJump::LivePlayer).value_or(0) : 0;
            if(Eligible(m,play,player) && CodeMatches(m)) {
                const bool forward=ForwardMatches(m);
                if(m.Read(player+0x1708)==Surface || forward) {
                    owned=true;
                    if(now>=reuse_after) {
                        owner=player; context=play; expires=now+Duration;
                        forward_allowed=forward;
                        const float speed=std::bit_cast<float>(m.Read(player+XzSpeed).value_or(0u));
                        moving_reference=std::isfinite(speed) && speed>=MovingThreshold &&
                            speed<=StockRange ? speed : 0.f;
                        reuse_after=now+ReuseDelay;
                        active=true;
                    }
                }
            }
        }
        if(owned)buttons&=~Button; // Do not turn held X into a shore item press.
    }
    template<class M> bool Live(M& m,U32 destination,std::int64_t now) {
        if(!active || !enabled.load(std::memory_order_relaxed))return false;
        if(now<last || now>expires || now-last>100000 || !Eligible(m,context,owner) ||
           (!forward_allowed && m.Read(owner+0x1708)==Forward)) {
            active=false;
            return false;
        }
        // AsymStep is shared between different float fields even while in
        // water. A vertical or unrelated destination must never be boosted.
        return destination==owner+XzSpeed;
    }
    float MovingReference() const {return moving_reference;}
private:
    bool previous=false,owned=false,active=false,forward_allowed=false;
    float moving_reference=0.f;
    U32 owner=0,context=0;
    unsigned epoch_=0;
    std::int64_t last=0,expires=0,reuse_after=0;
};
inline Input input;

template<class M,class R,class F>
void Handle(M& m,R& r,F& f,Input& control,std::int64_t now) {
    const U32 pc=r[15]-4; // Dynarmic publishes PC after the substituted ARM instruction.
    r[14]=pc+4;
    r[15]=Step;
    if(!control.Live(m,r[0],now))return;

    // AAPCS-VFP: r0=destination, s0=target, s1=up step, s2=down step.
    // Outside the power portion of a native stroke its target/up-step can
    // both be zero; a small positive acceleration makes an X press useful
    // there, while stock collision and requested heading remain in charge.
    // At neutral the plain surface actions already select the current facing;
    // the action/lock-on guards keep unrelated target-switch turns stock.
    const float target=std::bit_cast<float>(f[0]), up=std::bit_cast<float>(f[1]);
    const float down=std::bit_cast<float>(f[2]);
    const float speed=std::bit_cast<float>(m.Read(r[0]).value_or(0x7fc00000u));
    const float reference=control.MovingReference();
    if(!std::isfinite(target) || target<0.f || target>StockRange ||
       !std::isfinite(up) || up<0.f || up>60.f ||
       !std::isfinite(down) || down<0.f || down>3.f ||
       !std::isfinite(speed) || speed<0.f || speed>(reference>0.f?MovingSpeedCap:StockRange))return;
    if(reference<=0.f) {
        // Preserve Build 29's neutral/standing-water launch exactly.
        f[0]=std::bit_cast<U32>(std::clamp(target*1.4f,5.8f,StockRange));
        f[1]=std::bit_cast<U32>(std::max(up,0.8f));
        return;
    }
    // The swim helper clamps incoming speed every update and passes
    // target=0 during the glide portion of the stroke. A larger target
    // alone cannot clear that cap with the original 0.8 minimum up-step.
    // Anchor to speed at the tap (not our own boosted output), provide a
    // bounded up-step on either stroke phase, and let native math step to
    // the target. Leave s2 (deceleration) and all post-pulse physics stock.
    const float boosted=std::clamp(std::max(target,reference)*MovingMultiplier,5.8f,MovingSpeedCap);
    const float floor=std::clamp((boosted-speed)*2.f,0.f,MovingStepCap);
    f[0]=std::bit_cast<U32>(boosted);
    f[1]=std::bit_cast<U32>(std::max(up,floor));
}
} // namespace OOT3D::SwimBurst
