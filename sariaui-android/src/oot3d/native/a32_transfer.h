// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>

namespace OOT3D::NativePrototype {
using Word = std::uint32_t;

// Unaligned scalar LDR can straddle two independently backed pages.
// Resolve both fragments before touching the destination register.
template<Word PageSize, class Resolve>
bool ReadUnalignedWord(Word address, Word& value, Resolve resolve) {
    if (address > UINT32_MAX - 3) return false;
    const Word first = std::min<Word>(4, PageSize - address % PageSize);
    const auto* low = resolve(address, first);
    if (!low) return false;
    if (first == 4) {
        std::memcpy(&value, low, 4);
        return true;
    }
    const auto* high = resolve(address + first, 4 - first);
    if (!high) return false;
    auto* out = reinterpret_cast<std::uint8_t*>(&value);
    std::memcpy(out, low, first);
    std::memcpy(out + first, high, 4 - first);
    return true;
}

inline void LoadConstant(std::vector<Word>& code, Word dest, Word value) {
    code.push_back(0x52800000 | ((value & 65535) << 5) | dest);
    if (value >> 16) code.push_back(0x72a00000 | ((value >> 16) << 5) | dest);
}

// The image contains only offsets in this table. Function and object addresses
// are supplied by the active process, never serialized in a module.
struct NativeMemory {
    using Access = Word(*)(void*, Word address, Word* data, Word* base_register, Word updated_base);
    void* context;
    std::array<Access, 10> access;
    using Hook = Word(*)(void*, Word* registers);
    std::array<Hook, 2> frame_lights{};
    using BlockAccess = Word(*)(void*, Word address, Word* values, Word count);
    std::array<BlockAccess, 2> block_access{};
    using SupervisorCall = Word(*)(void*, Word immediate);
    SupervisorCall query_kernel{};
    Word* vfp_registers{};
    Word* fpscr{};
    Word thread_tls{};
    using Exclusive = Word(*)(void*, Word address, Word* result, Word value);
    std::array<Exclusive, 5> exclusive{}; // STREX, LDREX, CLREX, STREXH, LDREXH
    using VfpStack = Word(*)(NativeMemory*, Word* base, Word lane, Word count, Word mode);
    std::array<VfpStack, 2> vfp_stack{TransferVfpStack<false>, TransferVfpStack<true>};

    template<class Bus>
    void BindBlockAccess() {
        access[8] = TransferPair<Bus, false>;
        access[9] = TransferPair<Bus, true>;
        block_access = {
            [](void* ctx, Word addr, Word* words, Word count) -> Word {
                return static_cast<Bus*>(ctx)->StoreWords(addr, words, count);
            },
            [](void* ctx, Word addr, Word* words, Word count) -> Word {
                return static_cast<Bus*>(ctx)->LoadWords(addr, words, count);
            },
        };
    }

    template <class Bus>
    static NativeMemory Bind(Bus& bus) {
        return {&bus, {Transfer<Bus, &Bus::StoreWord>, Transfer<Bus, &Bus::LoadWord>,
                       Transfer<Bus, &Bus::StoreByte>, Transfer<Bus, &Bus::LoadByte>}};
    }

    template<class Bus>
    void BindNarrowAccess() {
        access[4] = Transfer<Bus, &Bus::StoreHalf>;
        access[5] = Transfer<Bus, &Bus::LoadHalf>;
        access[6] = LoadSigned<Bus, &Bus::LoadByte, 8>;
        access[7] = LoadSigned<Bus, &Bus::LoadHalf, 16>;
    }

private:
    template<class Bus, bool Load>
    static Word TransferPair(void* context, Word addr, Word* data, Word* base, Word updated) {
        if (addr & 3) return 0;
        auto& bus = *static_cast<Bus*>(context);
        if constexpr (Load) {
            std::array<Word, 2> pair;
            if (!bus.LoadWords(addr, pair.data(), 2)) return 0;
            std::copy(pair.begin(), pair.end(), data);
        } else if (!bus.StoreWords(addr, data, 2)) {
            return 0;
        }
        if (base) *base = updated;
        return 1;
    }

    template<bool Load>
    static Word TransferVfpStack(NativeMemory* bus, Word* base, Word lane, Word count, Word mode) {
        if (!bus->vfp_registers || !bus->block_access[Load] ||
            !count || lane >= 32 || count > 32 - lane) return 0;
        const Word bytes = 4 * count;
        const Word address = (mode & 1) ? *base : *base - bytes;
        Word* const bank = bus->vfp_registers + lane;
        if constexpr (Load) {
            std::array<Word, 32> staged;
            if (!bus->block_access[1](bus->context, address, staged.data(), count)) return 0;
            std::copy_n(staged.begin(), count, bank);
        } else if (!bus->block_access[0](bus->context, address, bank, count)) {
            return 0;
        }
        if (mode & 2) *base = (mode & 1) ? address + bytes : address;
        return 1;
    }

    template<class Bus, auto Read, unsigned Bits>
    static Word LoadSigned(void* context, Word address, Word* data, Word* base, Word updated) {
        Word raw{};
        if (!(static_cast<Bus*>(context)->*Read)(address, raw)) return 0;
        constexpr Word sign = 1u << (Bits - 1);
        *data = ((raw & (2 * sign - 1)) ^ sign) - sign;
        if (base) *base = updated;
        return 1;
    }
    template <class Bus, auto Operation>
    static Word Transfer(void* context, Word address, Word* data, Word* base, Word updated) {
        if (!(static_cast<Bus*>(context)->*Operation)(address, *data)) return 0;
        if (base) *base = updated;
        return 1;
    }
};
static_assert(offsetof(NativeMemory, access) == sizeof(void*));

struct SingleTransfer {
    Word rn, rd, offset, slot;
    bool pre_indexed, add, write_back, register_offset;
    bool Loads() const { return (slot & 1) || slot == 6; }
};

inline std::optional<SingleTransfer> DecodeTransfer(Word word) {
    if ((word >> 28) == 15) return {};
    const bool pre = word & (1u << 24), add = word & (1u << 23);
    const bool byte = word & (1u << 22), wb = word & (1u << 21), load = word & (1u << 20);
    const Word rn = (word >> 16) & 15, rd = (word >> 12) & 15;
    if (!pre && wb) return {}; // unprivileged transfer
    if (rd == 15 || ((!pre || wb) && (rn == 15 || rn == rd))) return {};
    if ((word & 0x0c000000) == 0x04000000) {
        if (rn == 15 && !load) return {};
        const bool reg = word & (1u << 25);
        if (reg && ((word & 0x10) || (word & 15) == 15 || rn == 15)) return {};
        return SingleTransfer{rn, rd, word & 4095, (Word(byte) << 1) | Word(load), pre, add, !pre || wb, reg};
    }
    if ((word & 0x0e000090) != 0x00000090) return {};
    const Word kind = (word >> 5) & 3; // H, signed B, signed H
    if (!kind) return {}; // multiply or synchronization encoding
    const bool imm = word & (1u << 22);
    if (!imm && ((word & 0xf00) || (word & 15) == 15 || rn == 15)) return {};
    const Word offset = (word & 15) | (imm ? ((word >> 4) & 0xf0) : 0);
    if (!load && kind >= 2) { // LDRD/STRD share the extra-transfer store encoding.
        const bool pair_load = kind == 2;
        if ((rd & 1) || rd >= 14 || ((!pre || wb) && rn == rd + 1) ||
            (rn == 15 && !pair_load) || (!imm && pair_load && (offset == rd || offset == rd + 1))) return {};
        return SingleTransfer{rn, rd, offset, 8u + Word(pair_load), pre, add, !pre || wb, !imm};
    }
    if (rn == 15 && !load) return {};
    const Word slot = kind == 1 ? 4 + Word(load) : 4 + kind;
    return SingleTransfer{rn, rd, offset, slot, pre, add, !pre || wb, !imm};
}

inline void EmitTransfer(const SingleTransfer& op, Word pc, std::vector<Word>& code) {
    // x0 = registers, x3 = NativeMemory. Tail-call a typed memory accessor
    // so it returns directly to the scheduler with success or failure in w0.
    const auto missing_memory = code.size();
    code.push_back(0); // cbz x3, failed
    code.push_back(0xaa0003e9); // mov x9,x0
    code.push_back(0xf9400070 | ((op.slot + 1) << 10)); // ldr x16,[x3,#slot]
    const auto missing_access = code.size();
    code.push_back(0); // cbz x16,failed
    code.push_back(0xf9400060); // ldr x0,[x3] (bus context)
    if (op.rn == 15) {
        const Word literal_base = pc + 8;
        code.push_back(0x52800005 | ((literal_base & 65535) << 5));
        code.push_back(0x72a00005 | ((literal_base >> 16) << 5));
    } else {
        code.push_back(0xb9400125 | (op.rn << 10)); // ldr w5,[x9,#rn*4]
    }
    if (op.register_offset) {
        const Word rm = op.offset & 15;
        const Word shift = (op.offset >> 5) & 3, count = op.offset >> 7;
        code.push_back(0xb9400126 | (rm << 10)); // ldr w6,[x9,#rm*4]
        if (shift == 3 && !count) { // RRX uses guest carry, even for non-S transfers
            code.push_back(0xb9400027); // ldr w7,[x1]
            code.push_back(0x531d74e7); // ubfx w7,w7,#29,#1
            code.push_back(0x53017cc6); // lsr w6,w6,#1
            code.push_back(0x2a077cc6); // orr w6,w6,w7,lsl #31
        } else if (shift == 1 && !count) {
            code.push_back(0x2a1f03e6); // LSR #32 gives zero
        } else if (shift || count) {
            const Word amount = count ? count : 31; // ASR #32 sign-fills
            code.push_back(0x2a0603e6 | (shift << 22) | (amount << 10));
        }
        code.push_back(op.add ? 0x0b0600a4 : 0x4b0600a4); // add/sub w4,w5,w6
    } else {
        code.push_back((op.add ? 0x110000a4 : 0x510000a4) | (op.offset << 10));
    }
    code.push_back(op.pre_indexed ? 0x2a0403e1 : 0x2a0503e1); // w1 = access address
    code.push_back(0x91000122 | ((op.rd * 4) << 10)); // x2 = &registers[rd]
    if (op.write_back)
        code.push_back(0x91000123 | ((op.rn * 4) << 10)); // x3 = &registers[rn]
    else
        code.push_back(0xaa1f03e3); // mov x3,xzr
    code.push_back(0xd61f0200); // br x16
    const auto offset = static_cast<Word>(code.size() - missing_memory);
    code[missing_memory] = 0xb4000003 | (offset << 5);
    code[missing_access] = 0xb4000010 | (static_cast<Word>(code.size() - missing_access) << 5);
    code.push_back(0x52800000); // mov w0,#0
    code.push_back(0xd65f03c0); // ret
}
} // namespace OOT3D::NativePrototype
