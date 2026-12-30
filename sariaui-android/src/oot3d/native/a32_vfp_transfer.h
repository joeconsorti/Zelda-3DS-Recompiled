// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "oot3d/native/a32_transfer.h"

namespace OOT3D::NativePrototype {
struct VfpStackTransfer {
    Word base, lane, count;
    bool load, up, write_back;
};

inline std::optional<VfpStackTransfer> DecodeVfpStack(Word word) {
    if ((word >> 28) == 15) return {};
    const Word base = (word >> 16) & 15;
    if (base == 15) return {};
    const Word form = word & 0x0f800e00;
    const bool up = form == 0x0c800a00, write_back = word & (1u << 21);
    if (!up && (form != 0x0d000a00 || !write_back)) return {}; // IA or DB!; exclude VLDR/VSTR
    const bool load = word & (1u << 20);
    const Word d = (word >> 22) & 1, vd = (word >> 12) & 15, count = word & 255;
    const bool wide = word & (1u << 8);
    if (wide && (d || (count & 1))) return {};
    const Word lane = 2 * vd + (wide ? 0u : d);
    if (!count || count > 32 - lane) return {};
    return VfpStackTransfer{base, lane, count, load, up, write_back};
}

inline void EmitVfpStack(const VfpStackTransfer& op, std::vector<Word>& code) {
    constexpr auto slot = offsetof(NativeMemory, vfp_stack) / sizeof(void*);
    code.push_back(0xb4000123); // cbz x3,failed
    code.push_back(0xf9400070 | ((slot + Word(op.load)) << 10));
    code.push_back(0xb40000f0); // cbz x16,failed
    code.push_back(0x91000001 | (op.base << 12)); // address of guest writeback register
    code.push_back(0xaa0303e0); // mov x0,x3
    code.push_back(0x52800002 | (op.lane << 5));
    code.push_back(0x52800003 | (op.count << 5));
    code.push_back(0x52800004 | ((Word(op.up) | (Word(op.write_back) << 1)) << 5)); // addressing mode
    code.push_back(0xd61f0200); // br x16
    code.push_back(0x52800000); // failed: mov w0,#0
    code.push_back(0xd65f03c0);
}

struct VfpMemoryTransfer {
    Word base, first_single, count, offset;
    bool load, add;
};

inline std::optional<VfpMemoryTransfer> DecodeVfpMemoryTransfer(Word word) {
    // VFPv2 VLDR/VSTR, immediate offset, no writeback. A D register occupies two S lanes.
    if ((word >> 28) == 15 || (word & 0x0f200e00) != 0x0d000a00) return {};
    const Word rn = (word >> 16) & 15, vd = (word >> 12) & 15, d = (word >> 22) & 1;
    const bool wide = word & (1u << 8), load = word & (1u << 20);
    if (wide && d) return {}; // ARM11 has D0-D15.
    if (rn == 15 && !load) return {}; // Only literal reads are supported.
    return VfpMemoryTransfer{rn, 2 * vd + (wide ? 0u : d), wide ? 2u : 1u,
                             4 * (word & 255), load, bool(word & (1u << 23))};
}

inline void EmitVfpMemoryTransfer(const VfpMemoryTransfer& op, Word pc, std::vector<Word>& code) {
    const auto no_bus = code.size();
    code.push_back(0); // cbz x3,failed
    constexpr auto bank = offsetof(NativeMemory, vfp_registers) / sizeof(void*);
    code.push_back(0xf9400069 | (bank << 10)); // ldr x9,[x3,#vfp_registers]
    const auto no_bank = code.size();
    code.push_back(0); // cbz x9,failed
    constexpr auto block = offsetof(NativeMemory, block_access) / sizeof(void*);
    code.push_back(0xf9400070 | ((block + Word(op.load)) << 10)); // ldr x16,[x3,#callback]
    const auto no_access = code.size();
    code.push_back(0); // cbz x16,failed
    if (op.base == 15) {
        LoadConstant(code, 1, pc + 8 + (op.add ? op.offset : 0u - op.offset));
    } else {
        code.push_back(0xb9400001 | (op.base << 10)); // ldr w1,[x0,#rn*4]
        code.push_back((op.add ? 0x11000021u : 0x51000021u) | (op.offset << 10));
    }
    code.push_back(0x91000129 | ((4 * op.first_single) << 10)); // add x9,x9,#lane_offset
    code.push_back(0xf9400060); // ldr x0,[x3] (guest bus context)
    code.push_back(0x52800003 | (op.count << 5)); // mov w3,#word_count
    if (op.load) {
        // Stage both words before changing the register, even if the second read faults.
        code.push_back(0xa9be7be9); // stp x9,x30,[sp,#-32]!
        code.push_back(0x910043e2); // add x2,sp,#16
        code.push_back(0xd63f0200); // blr x16
        code.push_back(0xa9407be9); // ldp x9,x30,[sp]
        code.push_back(0x34000060); // cbz w0,restore
        code.push_back(op.count == 1 ? 0xb94013e5 : 0xf9400be5); // ldr w5/x5,[sp,#16]
        code.push_back(op.count == 1 ? 0xb9000125 : 0xf9000125); // str w5/x5,[x9]
        code.push_back(0x910083ff); // restore: add sp,sp,#32
        code.push_back(0xd65f03c0); // ret
    } else {
        code.push_back(0xaa0903e2); // mov x2,x9 (source lanes)
        code.push_back(0xd61f0200); // br x16 (checked guest write)
    }
    const auto failed = code.size();
    code[no_bus] = 0xb4000003 | (Word(failed - no_bus) << 5);
    code[no_bank] = 0xb4000009 | (Word(failed - no_bank) << 5);
    code[no_access] = 0xb4000010 | (Word(failed - no_access) << 5);
    code.push_back(0x52800000); // mov w0,#0
    code.push_back(0xd65f03c0); // ret
}

enum class VfpDirection { ToCore, FromCore, ReadFpscr, WriteFpscr };

struct VfpTransfer {
    VfpDirection direction;
    Word rt, rt2, first_single, count;

    bool WritesLink() const {
        return (direction == VfpDirection::ToCore || direction == VfpDirection::ReadFpscr) && (rt == 14 || (count == 2 && rt2 == 14));
    }
};

inline std::optional<VfpTransfer> DecodeVfpTransfer(Word word) {
    if ((word >> 28) == 15) return {};
    const Word rt = (word >> 12) & 15;
    if ((word & 0x0fff0fff) == 0x0ef10a10) // VMRS Rt,FPSCR (Rt=15 copies NZCV).
        return VfpTransfer{VfpDirection::ReadFpscr, rt, 0, 0, 0};
    if (rt == 15) return {};
    if ((word & 0x0fff0fff) == 0x0ee10a10)
        return VfpTransfer{VfpDirection::WriteFpscr, rt, 0, 0, 0};
    const auto direction = (word & (1u << 20)) ? VfpDirection::ToCore : VfpDirection::FromCore;
    if ((word & 0x0fe00f7f) == 0x0e000a10) { // VMOV between Rt and Sn.
        const Word sn = ((word >> 15) & 30) | ((word >> 7) & 1);
        return VfpTransfer{direction, rt, 0, sn, 1};
    }
    if ((word & 0x0fe00ed0) != 0x0c400a10) return {};
    const Word rt2 = (word >> 16) & 15;
    if (rt2 == 15 || (direction == VfpDirection::ToCore && rt == rt2)) return {};
    // A VFPv2 double occupies two adjacent words in the thread's register bank.
    // Paired singles may start at an odd register. D16-D31 do not exist on ARM11.
    const bool paired_singles = !(word & (1u << 8));
    const Word extra = (word >> 5) & 1;
    if (!paired_singles && extra) return {};
    const Word first = ((word & 15) << 1) | (paired_singles ? extra : 0);
    if (first == 31) return {};
    return VfpTransfer{direction, rt, rt2, first, 2};
}

inline void EmitVfpTransfer(const VfpTransfer& op, std::vector<Word>& code) {
    const bool status = op.direction == VfpDirection::ReadFpscr || op.direction == VfpDirection::WriteFpscr;
    const auto offset = status ? offsetof(NativeMemory, fpscr) : offsetof(NativeMemory, vfp_registers);
    const auto missing_context = code.size();
    code.push_back(0); // cbz x3,failed
    code.push_back(0xf9400069 | (static_cast<Word>(offset / sizeof(void*)) << 10)); // ldr x9,[x3,#slot]
    const auto missing_state = code.size();
    code.push_back(0); // cbz x9,failed
    std::size_t unsupported_mode{};
    if (op.direction == VfpDirection::WriteFpscr) {
        code.push_back(0xb9400005 | (op.rt << 10)); // ldr w5,[x0,#rt*4]
        // NZCV, DN, FZ, rounding, IDC and cumulative exceptions are implemented.
        // Stop before changing FPSCR for unsupported enable or vector modes.
        LoadConstant(code, 4, ~0xf3c0009fu);
        code.push_back(0x6a0400bf); // tst w5,w4
        unsupported_mode = code.size();
        code.push_back(0); // b.ne failed
        code.push_back(0xb9000125); // str w5,[x9]
    } else if (status) {
        code.push_back(0xb9400125); // ldr w5,[x9] (FPSCR)
        if (op.rt == 15) {
            code.push_back(0xb9400024); // ldr w4,[x1] (CPSR)
            code.push_back(0x531c7ca5); // lsr w5,w5,#28
            code.push_back(0x33040ca4); // bfi w4,w5,#28,#4
            code.push_back(0xb9000024); // str w4,[x1]
        } else {
            code.push_back(0xb9000005 | (op.rt << 10)); // str w5,[x0,#rt*4]
        }
    } else {
        for (Word i = 0; i < op.count; ++i) {
            const Word core = (i == 0 ? op.rt : op.rt2) << 10;
            const Word fp = (op.first_single + i) << 10;
            if (op.direction == VfpDirection::ToCore) {
                code.push_back(0xb9400125 | fp); // ldr w5,[x9,#s*4]
                code.push_back(0xb9000005 | core); // str w5,[x0,#r*4]
            } else {
                code.push_back(0xb9400005 | core); // ldr w5,[x0,#r*4]
                code.push_back(0xb9000125 | fp); // str w5,[x9,#s*4]
            }
        }
    }
    code.push_back(0x52800020); // mov w0,#1
    code.push_back(0xd65f03c0); // ret
    if (unsupported_mode) code[unsupported_mode] = 0x54000001 | (Word(code.size() - unsupported_mode) << 5);
    code[missing_context] = 0xb4000003 | (static_cast<Word>(code.size() - missing_context) << 5);
    code[missing_state] = 0xb4000009 | (static_cast<Word>(code.size() - missing_state) << 5);
    code.push_back(0x52800000); // failed: mov w0,#0
    code.push_back(0xd65f03c0);
}
} // namespace OOT3D::NativePrototype
