// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <bit>
#include <optional>

#include "oot3d/manual_ground_jump.h"

namespace OOT3D::StockFootShadow {
using TitleScreen::U32;
// USA ActorShadow_DrawFeet, from the 3DS function map and the vendored
// OoT3D Randomizer's ActorShape_Init(...DrawFeet) use and Actor layout.
constexpr U32 DrawFeet = 0x1d04f4;
constexpr U32 SVC = 0xfff652;
constexpr U32 ShadowCallback = 0xc8, ShadowScale = 0xcc, ShadowAlpha = 0xd0;

// Replay either standard A32 PUSH prologue, always saving LR. This is a
// translated SVC rather than a memory patch, so fastmem cannot bypass it.
constexpr U32 PushRegisters(U32 word) {
    if (word == 0xe52de004u) // STR lr, [sp, #-4]!
        return 1u << 14;
    if ((word & 0xffffe000u) == 0xe92d4000u) // STMDB sp!, {registers, lr}
        return word & 0x5fffu;
    return 0;
}
constexpr U32 Instruction(U32 pc, U32 word) {
    return pc == DrawFeet && PushRegisters(word) ? (0xef000000u | SVC) : word;
}

// These eight words sit above the displaced native PUSH, in the real
// guest stack. No guest cave, host return map, or guest code writes. The
// record remains intact while the three-argument native body executes.
struct Scope {
    U32 tag, stack, link, actor, scale, alpha, check, reserved;
    static constexpr unsigned Words = 8;
    std::array<U32, Words> Pack() const {
        return {tag, stack, link, actor, scale, alpha, check, reserved};
    }
    static constexpr U32 Tag = 0x53465343u;
    static constexpr U32 Guard = 0x34c236feu;
    static Scope Save(U32 sp,U32 lr,U32 actor,U32 scale,U32 alpha) {
        return {Tag,sp,lr,actor,scale,alpha,Guard^sp^lr^actor^scale^alpha,0};
    }
    bool Valid(U32 at) const {
        return tag==Tag && !reserved && stack==at+Words*sizeof(U32) && !(stack&7u) &&
            TitleScreen::Pointer(actor,ShadowAlpha+4) && ReturnAddress(link) &&
            alpha<256u && check==(Guard^stack^link^actor^scale^alpha);
    }
    static bool ReturnAddress(U32 address) {
        const auto pc=address&~1u;
        return pc>=0x100000u && pc<0x14000000u && pc!=DrawFeet &&
            ((address&1u) || !(pc&3u));
    }
};

template<class M> bool Player(M& m,U32 actor,U32 play) {
    // r0/r2 are the native actor/play arguments. Check the actual PlayState
    // owner instead of requiring a HUD context or a grounded/clearance state.
    if (!TitleScreen::Pointer(actor,ShadowAlpha+4) ||
        !TitleScreen::Pointer(play,GroundJump::LivePlayer+4) ||
        (m.Read(actor).value_or(~0u)&0xffffu)!=0u ||
        m.Read(actor+ShadowCallback)!=DrawFeet)
        return false;
    return m.Read(play+0x43c)==actor || m.Read(play+GroundJump::LivePlayer)==actor;
}

enum class Result { Unhandled, Native, Suppressed, Restored };

template<class M, class R> Result Handle(M& m,R& r,U32& cpsr,bool enabled) {
    constexpr unsigned bytes=Scope::Words*sizeof(U32);
    if (r[15]!=DrawFeet+4)
        return Result::Unhandled;
    const U32 registers=PushRegisters(m.Read(DrawFeet).value_or(0));
    if (!registers)
        return Result::Unhandled;
    const U32 sp=r[13];
    // This check comes before the setting gate: turning shadows off or
    // loading a state from inside a scoped draw cannot prevent restoration.
    if (m.Read(sp)==Scope::Tag) {
        std::array<U32,Scope::Words> record{};
        if (m.ReadWords(sp,record)) {
            const auto [tag,stack,link,actor,scale,alpha,check,reserved]=record;
            const Scope saved{tag,stack,link,actor,scale,alpha,check,reserved};
            if (saved.Valid(sp)) {
                // Only restore original opacity and scale. The neighboring
                // feet-floor flag written by the real callback is untouched.
                // The callback can transiently change the shape function;
                // match the actor, never restore the shape function itself.
                if (m.Mapped(actor+ShadowScale,8) &&
                    (m.Read(actor).value_or(~0u)&0xffffu)==0u) {
                    m.Write(actor+ShadowScale,scale);
                    m.Write8(actor+ShadowAlpha,alpha);
                }
                m.Write(sp,0u);
                r[13]=stack;
                if (r[14]==DrawFeet)
                    r[14]=link;
                r[15]=link&~1u;
                cpsr=(cpsr&~0x20u)|((link&1u)<<5);
                return Result::Restored;
            }
        }
    }
    const U32 pushed_bytes=std::popcount(registers)*sizeof(U32);
    if (sp<pushed_bytes || !m.Mapped(sp-pushed_bytes,pushed_bytes))
        return Result::Unhandled;
    const U32 actor=r[0],lr=r[14];
    const bool candidate=enabled && !(sp&7u) && sp>=pushed_bytes+bytes &&
        Scope::ReturnAddress(lr) && m.Mapped(lr&~3u,4) && Player(m,actor,r[2]) &&
        m.Mapped(actor+ShadowScale,8) &&
        m.Mapped(sp-pushed_bytes-bytes,pushed_bytes+bytes);
    const auto scale=candidate ? m.Read(actor+ShadowScale) : std::optional<U32>{};
    const auto alpha=candidate ? m.Read(actor+ShadowAlpha) : std::optional<U32>{};
    bool suppress=false;
    if (scale && alpha) {
        const auto record=Scope::Save(sp,lr,actor,*scale,*alpha&255u).Pack();
        suppress=m.WriteWords(sp-bytes,record);
    }
    const U32 native_sp=suppress ? sp-bytes : sp;
    const U32 native_lr=suppress ? DrawFeet : lr;
    U32 dst=native_sp-pushed_bytes;
    for (unsigned reg=0;reg<15;++reg) {
        if (!(registers & (1u<<reg)))
            continue;
        m.Write(dst,reg==14 ? native_lr : r[reg]);
        dst+=sizeof(U32);
    }
    r[13]=native_sp-pushed_bytes;
    r[14]=native_lr;
    if (suppress) {
        // The original light and actor callbacks continue executing. Hide
        // this one draw even if its material ignores opacity in some scenes.
        m.Write(actor+ShadowScale,0u);
        m.Write8(actor+ShadowAlpha,0u);
    }
    return suppress ? Result::Suppressed : Result::Native;
}
} // namespace OOT3D::StockFootShadow
