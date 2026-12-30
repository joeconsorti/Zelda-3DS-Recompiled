// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include "oot3d/hud_fade.h"
#include "oot3d/pause_menu.h"

namespace OOT3D::RollDash {
using TitleScreen::U32;
inline std::atomic<bool> enabled{false};
constexpr U32 FirstSVC=0xfff1a8, ButtonA=1, RunAction=0x4ba378;
constexpr U32 PlayerOffset=0x20ac, MotionOffset=0x221c, State1=0x1710, State2=0x1714;
constexpr U32 Action=0x1708, AnimIndex=0x284, RunWordGroup=0x2000;
constexpr U32 RollAnimations=0x53a7c0, Save=0x587958;
// Percentages are independent because movement and animation have separate guest load sites.
inline constexpr int DefaultPercent=135, MinPercent=50, MaxPercent=300;
inline std::atomic<int> movement_percent{DefaultPercent}, animation_percent{DefaultPercent};
inline std::atomic<int> ground_percent{100};
struct SpeedSite {U32 pc,instruction; unsigned base,vfp;};
// USA Rev 1: the stock VLDRs reproduced by the pinned Randomizer wrappers.
// Randomizer owns these PCs while a generated package is active.
constexpr std::array<SpeedSite,2> Sites{{
    {0x251d34,0xed960a87,6,0},  // VLDR s0, [r6,#0x21c]; VSTR into actor.speedXZ
    {0x2be70c,0xedd58a87,5,17}, // VLDR s17,[r5,#0x21c]; stock run animation speed
}};
inline U32 Instruction(U32 pc,U32 word) {
    for(unsigned i=0;i<Sites.size();++i)
        if(pc==Sites[i].pc && word==Sites[i].instruction)return 0xef000000|(FirstSVC+i);
    return word;
}
template<class M> bool CodeMatches(M& m) {
    return m.Read(Sites[0].pc)==Sites[0].instruction && m.Read(Sites[1].pc)==Sites[1].instruction &&
        m.Read(Sites[0].pc+4)==0xed840a1bu && m.Read(0x449a0c)==Save &&
        m.Read(0x447348)==0x55bec0u;
}
template<class M> bool Rolling(M& m,U32 player) {
    // SkelAnime::animIndex and the six stock roll clips by modelAnimType.
    const unsigned model=m.Read(player+0x1b0).value_or(~0u)>>24;
    if(model>=6)return false;
    const U32 clip=m.Read(RollAnimations+4*model).value_or(0);
    return clip>0 && clip<0x246 && m.Read(player+AnimIndex)==clip;
}
struct Movement { U32 player{},play{},action{}; bool grounded{}; };
template<class M> Movement ReadMovement(M& m) {
    const U32 play=m.Read(PauseMenu::UI+0xc).value_or(0);
    if(!HUDFade::GameplayReady(m,play) || PauseMenu::Active(m) ||
       m.Read(HUDFade::Main+0x34)!=2u || m.Read(PauseMenu::UI+0x20)!=0u)
        return {};
    const auto health=m.Read(Save+0x44),cutscene=m.Read(play+0x22a0);
    if(!health || std::bit_cast<std::int16_t>(std::uint16_t(*health))<=0 ||
       !cutscene || (*cutscene&0xff))return {};
    const U32 player=m.Read(play+PlayerOffset).value_or(0);
    if(!TitleScreen::Pointer(player,0x2a4c))return {};
    const auto flags=m.Read(player+State1), flags2=m.Read(player+State2);
    const auto ground=m.Read(player+0x90), action=m.Read(player+Action);
    // Triaevum's cancel mask plus Saria's verified interaction restrictions.
    // Keep rejecting ladders, swimming, riding and interaction states even
    // while suspending a dash. Lack of ground contact alone is recoverable.
    if(!flags || !flags2 || !ground || !action ||
       (*flags&0x28b3ae30u) || (*flags2&0x40400u) || *action==0x4be20cu)
        return {};
    return {player,play,*action,(*ground&1)!=0};
}
class Input {
public:
    // Guest-owner publication is consumed by the emulation-thread speed sites.
    U32 Player() const { return armed_player.load(std::memory_order_relaxed); }
    template<class M> void Poll(M& m,U32 buttons,int x,int y,bool live,unsigned epoch,std::int64_t now) {
        const bool down=(buttons&ButtonA)!=0, pressed=down && !previous_a;
        previous_a=down;
        if(epoch!=epoch_ || now<last_) {Reset();epoch_=epoch;}
        last_=now;
        const bool moving=std::abs(x)>=26 || std::abs(y)>=26;
        if(!enabled.load(std::memory_order_relaxed) || !live || (buttons&0x0f0eu)) {
            Reset();return;
        }
        const auto [player,play,action,grounded]=ReadMovement(m);
        if(!player) {Reset();return;}
        if(owner!=player || context!=play) {
            Reset();
            owner=player;context=play;
        }

        // Observe actual contact edges independently of the roll latch or A.
        // An airborne first observation (load, menu exit, changed actor, etc.)
        // cannot establish takeoff by itself.
        if(!grounded) {
            ClearRoll();
            if(contact==Contact::Ground) {
                contact=Contact::Air;
            } else if(contact==Contact::Landing) {
                contact=Contact::Unobserved;
            }
            if(contact==Contact::Air && Rolling(m,player))
                contact=Contact::Unobserved;
            return;
        }

        if(contact==Contact::Air && down && CodeMatches(m)) {
            contact=Contact::Landing;
            contact_deadline=now+LandingWindow;
        } else if(contact!=Contact::Landing) {
            contact=Contact::Ground;
        }
        if(!down) {ClearRoll();contact=Contact::Ground;return;}
        const bool rolling=Rolling(m,player);
        const bool running=action==RunAction;
        if(contact==Contact::Landing) {
            if(now>contact_deadline || rolling) {
                contact=Contact::Ground;
            } else {
                if(moving && running) {
                    contact=Contact::Ground;
                    Arm(player);
                }
                // Idle landing animation or a briefly centered stick is not a
                // roll press. Wait for the normal action, within the window.
                return;
            }
        }

        if(!moving) {ClearRoll();return;}
        switch(phase) {
        case Phase::Idle:
            if(!pressed || rolling || !CodeMatches(m))return;
            phase=Phase::Press;deadline=now+250000;
            break;
        case Phase::Press:
            if(now>deadline)ClearRoll();
            else if(rolling) {phase=Phase::Roll;deadline=now+900000;}
            break;
        case Phase::Roll:
            if(now>deadline) {ClearRoll();break;}
            if(rolling)break;
            phase=Phase::Recover;deadline=now+140000;
            [[fallthrough]];
        case Phase::Recover:
            if(now>deadline || rolling)ClearRoll();
            else if(running)Arm(player);
            break;
        case Phase::Dash:
            if(rolling || !running)ClearRoll();
            break;
        }
    }
private:
    enum class Phase { Idle,Press,Roll,Recover,Dash };
    enum class Contact { Unobserved,Ground,Air,Landing };
    static constexpr std::int64_t LandingWindow=300000;
    void ClearRoll() {
        if(phase==Phase::Dash)armed_player.store(0,std::memory_order_relaxed);
        phase=Phase::Idle;
    }
    void Reset() {
        ClearRoll();
        contact=Contact::Unobserved;
        owner=context=0;
    }
    void Arm(U32 player) {
        phase=Phase::Dash;
        armed_player.store(player,std::memory_order_relaxed);
    }
    std::atomic<U32> armed_player{0};
    Phase phase=Phase::Idle;
    Contact contact=Contact::Unobserved;
    bool previous_a=false;
    U32 owner=0,context=0;
    unsigned epoch_=0;
    std::int64_t deadline=0,contact_deadline=0,last_=0;
};
inline Input input;

template<class M,class R,class F>
void Handle(M& m,R& r,F& f,unsigned site,const Input& control,bool vanilla) {
    const auto& native=Sites[site];
    // Execute exactly the displaced VLDR, regardless of toggle/input state.
    // Only its destination VFP register may change; the ordinary guest keeps
    // all collision, acceleration, animation and subsequent branches.
    const U32 original=m.Read(r[native.base]+0x21c).value_or(0);
    f[native.vfp]=original;
    if(!vanilla)return;
    const U32 player=r[native.base]-RunWordGroup;
    const bool dashing=player && control.Player()==player && enabled.load(std::memory_order_relaxed);
    // The ground setting changes the displacement operand only. Ordinary
    // animation keeps its native cadence, including when walking speed is customized.
    const int ground=site==0 ? ground_percent.load(std::memory_order_relaxed) : 100;
    if(!dashing && ground==100)return;
    if((site==0 && r[4]!=player) || !TitleScreen::Pointer(player,0x2a4c))return;
    const auto movement=ReadMovement(m);
    if(movement.player!=player || !movement.grounded || movement.action!=RunAction ||
       Rolling(m,player))return;
    const float speed=std::bit_cast<float>(original);
    // Normal positive forward running only. Avoid bad words, massive
    // custom physics, backwards speed and exceptional movement.
    if(std::isfinite(speed) && speed>0.f && speed<=12.f) {
        const auto& dash_percent=site==0 ? movement_percent : animation_percent;
        const int dash=dashing ? dash_percent.load(std::memory_order_relaxed) : 100;
        const float factor=std::clamp((ground/100.f)*(dash/100.f),MinPercent/100.f,MaxPercent/100.f);
        f[native.vfp]=std::bit_cast<U32>(speed*factor);
    }
}
} // namespace OOT3D::RollDash
