// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to SariaUI-v1.0.0. Project revision 2026-12-30.
#pragma once
#include <atomic>
#include <cstdint>

namespace OOT3D::QOL {
inline std::atomic<bool> disable_navi{false};
inline std::atomic<bool> disable_heart_beep{false};
inline std::atomic<bool> fast_ladder{false};
inline std::atomic<int> climb_speed_percent{100};
#if defined(__ANDROID__)
inline constexpr bool LegacyClimbAcceleration=false;
inline std::atomic<bool> climb_hop{true};
#else
inline constexpr bool LegacyClimbAcceleration=true;
inline std::atomic<bool> climb_hop{false};
#endif
inline std::atomic<bool> fast_loading{true};
inline std::atomic<bool> no_bombchu_first_person{false};
inline std::atomic<bool> hide_sheikah_stones{true};
inline std::atomic<bool> dirty{false};
inline std::atomic<unsigned> reset_epoch{0};
inline void Reset() {++reset_epoch;}

// Owned by the emulation thread. UI/state-load resets use an epoch so they
// never race with the edge detector. All times are emulated microseconds.
struct Taps {
    bool previous=false,pending=false,followup=false;
    std::int64_t polled=0;
    std::uint32_t owner=0;
    unsigned epoch=0;
    void Clear() {pending=followup=false;owner=0;}
    void Poll(bool pressed,bool eligible,std::uint32_t player,std::int64_t now) {
        const auto next=reset_epoch.load();
        if(next!=epoch || !eligible || player!=owner || now<polled || now-polled>100000) {
            Clear();previous=pressed;epoch=next;owner=eligible?player:0;polled=now;
            return;
        }
        const bool edge=pressed&&!previous;previous=pressed;polled=now;
        pending|=edge;
    }
    bool Ready(std::uint32_t player,std::int64_t now) const {
        return fast_ladder.load() && epoch==reset_epoch.load() && owner==player &&
            now>=polled && now-polled<=100000;
    }
    bool Boost(std::uint32_t player,std::int64_t now) {
        if(!Ready(player,now)) {Clear();return false;}
        // MM3D 0x1e5020: B's press edge sets a one-update latch. The
        // following update boosts and clears it, ignoring another edge.
        // Advance here at native climb cadence, not at HID polling cadence.
        const bool boost=followup || pending;
        followup=!followup && pending;
        pending=false;
        return boost;
    }
};
inline Taps taps;

// X is owned only while moving on a verified native climb. Retain
// ownership to physical release across a hop/dismount, so it cannot turn
// into a jump, a swim burst, or an equipped-item press on the next frame.
inline constexpr std::uint32_t ClimbHopButton=1u<<10;
struct ClimbHopInput {
    static constexpr std::int64_t Timeout=100000;
    bool previous=false,previous_live=false,consumed=false;
    unsigned remaining=0,epoch=0;
    std::uint32_t owner=0,context=0;
    std::int64_t polled=0;

    void Cancel() {remaining=0;owner=context=0;}
    void Filter(std::uint32_t& buttons,bool eligible,bool live,std::uint32_t player,
                std::uint32_t play,std::int64_t now) {
        const bool pressed=(buttons&ClimbHopButton)!=0;
        const unsigned next=reset_epoch.load();
        const bool continuous=previous_live && live && epoch==next &&
                              now>=polled && now-polled<=Timeout;
        if(!continuous || !eligible || owner!=player || context!=play)Cancel();
        if(eligible) {
            owner=player;context=play;
            // Refresh the two-update boost on a real new edge, including
            // fast taps during the previous hop. Do not queue extra frames.
            if(continuous && pressed && !previous)remaining=2;
        }
        if(!pressed || !live)consumed=false;
        else if(eligible)consumed=true;
        if(consumed)buttons&=~ClimbHopButton;
        previous=pressed;previous_live=live;epoch=next;polled=now;
    }
    bool Ready(std::uint32_t player,std::uint32_t play,std::int64_t now) const {
        return remaining && climb_hop.load() && epoch==reset_epoch.load() &&
            owner==player && context==play && now>=polled && now-polled<=Timeout;
    }
    bool Boost(std::uint32_t player,std::uint32_t play,std::int64_t now) {
        if(!Ready(player,play,now)) {Cancel();return false;}
        --remaining;
        return true;
    }
};
inline ClimbHopInput climb_hop_input;

}
