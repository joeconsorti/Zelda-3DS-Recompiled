// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace OOT3D::AndroidTouchItems {
enum Slot : unsigned { A, B, X, Y, I, II, SlotCount };
constexpr unsigned Bit(Slot slot) { return 1u << slot; }
constexpr unsigned All = (1u << SlotCount) - 1;
constexpr unsigned DpadControl = 1u << SlotCount;
constexpr unsigned AllVisibleControls = All | DpadControl;
constexpr unsigned Empty = 0xff;
constexpr unsigned AtlasCells = 12 * 12;
constexpr unsigned NaviSprite = AtlasCells;  // Separate native menu-atlas artwork.
constexpr unsigned NaviCode = (1u<<11)-1;
constexpr std::uint32_t Save = 0x587958;

// The Java canvas owns the control bounds; the emulation thread owns the guest
// inventory. Publish an allocation-free value, never read guest RAM in JNI.
inline std::atomic<unsigned> requested_controls{0};
inline std::atomic<bool> atlas_ready{false};
inline std::atomic<std::uint64_t> snapshot{0};
inline std::atomic<std::uint64_t> dpad_snapshot{0};

constexpr bool ValidItem(unsigned id) { return id < AtlasCells; }

template<class M> std::array<unsigned, SlotCount> ReadItems(M& memory, bool reserve_x) {
    // Live ItemEquips::buttonItems: B, Y, X, I, II. This follows changes
    // to assignments and bottled contents, not inventory grid positions.
    const auto b_y_x_i = memory.Read(Save + 0x80).value_or(0xffffffffu);
    const auto ii = memory.Read(Save + 0x84).value_or(0xffffffffu);
    // A is the contextual action input, not an inventory assignment.
    auto items = std::array{Empty, b_y_x_i & 255, (b_y_x_i >> 16) & 255,
                            (b_y_x_i >> 8) & 255, b_y_x_i >> 24, ii & 255};
    if (reserve_x) items[X] = Empty;
    for (auto& item : items) if (!ValidItem(item)) item = Empty;
    return items;
}

// US Rev 1 SaveContext inventory starts at 0x8c; its signed ammo bytes follow
// the 26 item slots. Slot IDs (not sprite IDs) index ammo. In particular the
// Bombchu/bean IDs differ from their slots, and elemental bows share arrows.
// Layout reference: zeldaret/oot3d/include/z3Dsave.hpp and z3Ditem.hpp.
constexpr std::uint32_t AmmoBase = Save + 0xa6;
struct AmmoItem { unsigned item, inventory_slot; };
constexpr std::array AmmoItems{
    AmmoItem{0x00, 0}, AmmoItem{0x01, 1}, AmmoItem{0x02, 2},
    AmmoItem{0x03, 3}, AmmoItem{0x06, 6}, AmmoItem{0x09, 8},
    AmmoItem{0x10, 14}, AmmoItem{0x38, 3}, AmmoItem{0x39, 3}, AmmoItem{0x3a, 3},
};

// One coherent atomic value: contextual A has no item; B/X/Y/I/II each use
// an 11-bit code. Codes 1..144 are plain sprites; higher codes bundle both
// sprite identity and a nonnegative s8 ammo count (including empty = 0).
constexpr unsigned SlotBits = 11;
constexpr unsigned SlotMask = (1u << SlotBits) - 1;
constexpr unsigned AlphaShift = SlotBits * (SlotCount - 1);
constexpr unsigned CountBase = AtlasCells + 1;
constexpr unsigned CountValues = 128;
static_assert(CountBase + AmmoItems.size() * CountValues - 1 < NaviCode);
static_assert(AlphaShift + 4 <= 64);

template<class M> unsigned ItemCode(M& memory, unsigned item) {
    if (!ValidItem(item)) return 0;
    for (unsigned i = 0; i < AmmoItems.size(); ++i) {
        if (AmmoItems[i].item != item) continue;
        const auto address = AmmoBase + AmmoItems[i].inventory_slot;
        if (const auto word = memory.Read(address & ~3u)) {
            const auto count = (*word >> ((address & 3u) * 8)) & 255u;
            if (count < CountValues) return CountBase + i * CountValues + count;
        }
        break; // Missing RAM or negative sentinel: keep icon, not a made-up number.
    }
    return item + 1;
}

template<class M> std::uint64_t Pack(M& memory, const std::array<unsigned, SlotCount>& items,
                                    unsigned controls, float alpha) {
    std::uint64_t value{};
    for (unsigned i = B; i < SlotCount; ++i)
        if (controls & (1u << i))
            value |= std::uint64_t(ItemCode(memory, items[i])) << (SlotBits * (i - 1));
    const auto visible = std::isfinite(alpha) ? std::lround(std::clamp(alpha, 0.f, 1.f) * 15) : 0;
    return value | (std::uint64_t(visible) << AlphaShift);
}

// Four directional slots, each a generic item/count code plus separate
// opacity. Any future assignment can use ItemCode without changing Android.
constexpr unsigned DpadSlotBits=SlotBits+4;
static_assert(4*DpadSlotBits<=64);
struct DpadSlot {unsigned item{Empty};float opacity{};};
template<class M> std::uint64_t PackDpad(M& memory,const std::array<DpadSlot,4>& directional_items) {
    std::uint64_t value{};
    for (unsigned i=0;i<directional_items.size();++i) {
        const auto& slot=directional_items[i];
        const auto alpha=std::isfinite(slot.opacity) ?
            std::lround(std::clamp(slot.opacity,0.f,1.f)*15) : 0;
        if (!alpha) continue;
        const auto code=slot.item==NaviSprite ? NaviCode : ItemCode(memory,slot.item);
        if (code) value|=(std::uint64_t(code)|(std::uint64_t(alpha)<<SlotBits))<<(i*DpadSlotBits);
    }
    return value;
}
inline bool DpadRequested() {
    return atlas_ready.load(std::memory_order_acquire) &&
        (requested_controls.load(std::memory_order_relaxed)&DpadControl);
}

inline unsigned Controls() {
    const unsigned mask = requested_controls.load(std::memory_order_relaxed);
    return mask != 0 && atlas_ready.load(std::memory_order_acquire) ? mask & All : 0;
}

constexpr std::uint32_t ToArgb(std::uint32_t rgba) { return (rgba >> 8) | (rgba << 24); }
} // namespace OOT3D::AndroidTouchItems
