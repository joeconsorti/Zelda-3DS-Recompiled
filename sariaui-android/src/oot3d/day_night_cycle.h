// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

namespace OOT3D::DayNightCycle {

inline constexpr int MaxSetting = 17; // 0 = native; 1..17 = 4:00..12:00.
inline std::atomic<bool> enabled{true};
inline std::atomic<int> length{MaxSetting};

constexpr unsigned Seconds(int setting) {
    return setting <= 0 ? 0 : 240u + 30u * unsigned(std::min(setting, MaxSetting) - 1);
}

using U32 = std::uint32_t;
using U16 = std::uint16_t;
constexpr U32 Save = 0x587958, Clock = Save + 0xc, SongState = Save + 0x15b0, GameMode = Save + 0x14e4;
constexpr U32 SVC = 0xfffecc;
constexpr U32 ProbeBegin = 0x45bd50, ProbeEnd = 0x45fd50;
// The USA Rev 1 file-select patch ends at 0x45dbd4. Keep the
// substitutable store window disjoint from other instruction owners.
constexpr U32 StoreBegin = 0x45dc00, StoreEnd = 0x45ea00;
constexpr unsigned DayStart = 0x4555, DayUnits = 0x7aac, CycleUnits = 0x10000;
constexpr unsigned WeightedUnits = CycleUnits + DayUnits;
// The 3DS clock runs on native 30 Hz gameplay updates, never interpolated frames.
constexpr unsigned UpdatesPerSecond = 30;

constexpr bool Night(U16 time) {
    return unsigned(time) - DayStart >= DayUnits;
}

// Offset, immediate, no base writeback; preserve the native instruction's condition.
constexpr bool IsClockStore(U32 op) {
    return (op >> 28) < 15 && (op & 0x0ff00fff) == 0x01c000bc &&
           ((op >> 16) & 15) != 15 && ((op >> 12) & 15) != 15;
}

constexpr U32 LiteralAddress(U32 pc, U32 op) {
    if ((op >> 28) >= 15 || (op & 0x0f7f0000) != 0x051f0000)
        return 0;
    const auto offset = op & 0xfff;
    return (op & 0x00800000) ? pc + 8 + offset : pc + 8 - offset;
}

struct Sites {
    std::array<U32, 8> pc{};
    std::array<U32, 8> original{};
    unsigned count{};
    U32 speed{};

    U32 Patch(U32 addr, U32 op) const {
        for (unsigned i = 0; i < count; ++i)
            if (pc[i] == addr && original[i] == op)
                return (op & 0xf0000000) | 0x0f000000 | SVC;
        return op;
    }
};

// Locate the environment update in USA Rev 1, rather than transplant a EUR
// code address. The companion light schedule identifies its literal pool;
// only candidate clock stores after references to both Save and the speed
// are installed. At runtime the store still has to resolve to the real clock.
// Structural reference: TriAevum's native time-speed and transition notes,
// docs/TRIAEVUM_SCENE_ENVIRONMENT_TOOLING.md (EUR revision 0).
template<class Read>
Sites Resolve(Read read) {
    const auto word = [&](U32 addr) { return read(addr).value_or(0); };
    Sites result{};
    for (U32 pool = ProbeBegin + 0xb00; pool < ProbeEnd - 0x30; pool += 4) {
        if (word(pool) != Save || word(pool - 0x18) != Save + 0x1500)
            continue;
        const U32 speed_table = word(pool + 0x18);
        if (speed_table < 0x510000 || speed_table >= 0x55b000 ||
            (speed_table & 3) || word(pool + 0x28) != speed_table + 0x48)
            continue;
        Sites candidate{};
        candidate.speed = speed_table + 0xa;
        U32 save_ref = 0, speed_ref = 0;
        for (U32 at = pool - 0x620; at < pool - 0x20; at += 4) {
            const U32 op = word(at);
            const U32 literal = LiteralAddress(at, op);
            if (literal == pool)
                save_ref = at;
            else if (literal == pool + 0x18)
                speed_ref = at;
            if (at < StoreBegin || at >= StoreEnd || !IsClockStore(op) ||
                !save_ref || !speed_ref ||
                at - save_ref > 0x240 || at - speed_ref > 0x240)
                continue;
            if (candidate.count == candidate.pc.size())
                return {};
            candidate.original[candidate.count] = op;
            candidate.pc[candidate.count++] = at;
        }
        if (!candidate.count)
            continue;
        if (result.count)
            return {}; // Do not choose between matches.
        result = candidate;
    }
    return result;
}

struct Pace {
    unsigned fraction{};
    unsigned previous_setting{};
    U16 last_value{};
    bool continuous{};

    void Reset() { continuous = false; }

    U16 Advance(U16 previous, U16 next, unsigned rate, int setting, bool natural) {
        const unsigned seconds = Seconds(setting);
        const unsigned delta = U16(next - previous);
        const unsigned factor = Night(previous) ? 2 : 1;
        // 1x or 2x native debug scalar. Song/cutscene/scene writes pass through.
        const unsigned base1 = (rate + 1) / 3, base2 = (2 * rate + 1) / 3;
        if (!seconds || !natural || !rate || rate > 0x40 || !delta ||
            (delta != base1 * factor && delta != base2 * factor)) {
            Reset();
            return next;
        }
        if (!continuous || last_value != previous || previous_setting != seconds)
            fraction = 0;
        previous_setting = seconds;
        continuous = true;
        // W = twice the daytime units plus the nighttime units.
        const unsigned ticks = 2 * seconds * UpdatesPerSecond;
        if (WeightedUnits * factor >= delta * ticks) {
            fraction = 0; // Never make a slowly authored scene run faster.
            return last_value = next;
        }
        const unsigned sum = fraction + WeightedUnits * factor;
        fraction = sum % ticks;
        return last_value = U16(previous + sum / ticks);
    }
};

} // namespace OOT3D::DayNightCycle
