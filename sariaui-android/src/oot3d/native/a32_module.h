// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include <sys/mman.h>
#include "core/arm/dynarmic/arm_tick_counts.h"
#include "oot3d/native/frame_lights.h"
#include "oot3d/native/a32_block_transfer.h"
#include "oot3d/native/a32_multiply.h"
#include "oot3d/native/a32_dsp.h"
#include "oot3d/native/a32_svc.h"
#include "oot3d/native/a32_sync.h"
#include "oot3d/native/a32_vfp_arithmetic.h"
#include "oot3d/native/a32_vfp_compare.h"
#include "oot3d/native/a32_vfp_transfer.h"

#ifdef SARIA_GAME_RECOMP
#include "../../../static-recomp/phone/runner.hpp"
#include "oot3d/native/game_sites.h"
#endif
namespace OOT3D::NativePrototype {
struct CoverageFailure {
    Word pc, from;
    const char* reason;
    Word function_entry{}, caller{}, link_origin{};
};

struct Operation {
    Word opcode, rd, rn, operand;
    bool immediate, set_flags, rotated_immediate;
    Word shift_kind, shift_count;
    bool register_shift;
};

inline std::optional<Operation> Decode(Word word) {
    if ((word >> 28) == 15 || (word & 0x0c000000)) return {};
    const bool imm = word & (1u << 25);
    const bool register_shift = !imm && (word & 0x10);
    if (register_shift && ((word & 0x80) || (word & 15) == 15 || ((word >> 8) & 15) == 15 ||
                           ((word >> 16) & 15) == 15)) return {};
    const bool set_flags = word & (1u << 20);
    const Word op = (word >> 21) & 15, rn = (word >> 16) & 15, rd = (word >> 12) & 15;
    const bool test = op >= 8 && op <= 11;
    if (test && (!set_flags || rd != 0)) return {};
    if (!test && rd == 15) return {}; // writing PC also changes control flow
    if ((op == 13 || op == 15) && rn) return {};
    const Word rotation = ((word >> 8) & 15) * 2;
    const Word operand = imm ? std::rotr(word & 255, int(rotation)) : word & 15;
    return Operation{op, rd, rn, operand, imm, set_flags, imm && rotation != 0,
                     (word >> 5) & 3, register_shift ? (word >> 8) & 15 : (word >> 7) & 31, register_shift};
}

enum class UnaryKind { CountLeadingZeros, ReverseBytes, ReverseHalfwordBytes, ReverseSignedHalfword, SignByte, SignHalf, ZeroByte, ZeroHalf };

struct UnaryOperation {
    UnaryKind kind;
    Word rd, rm;
    Word rotation{};
    Word addend = 15; // Rn == PC selects the extend-only encoding.
};

inline std::optional<UnaryOperation> DecodeUnary(Word word) {
    const Word rd = (word >> 12) & 15, rm = word & 15;
    if ((word >> 28) == 15 || rd == 15 || rm == 15) return {};
    const Word rotation = ((word >> 10) & 3) * 8;
    const Word addend = (word >> 16) & 15;
    switch (word & 0x0ff003f0) {
    case 0x06a00070: return UnaryOperation{UnaryKind::SignByte, rd, rm, rotation, addend};
    case 0x06b00070: return UnaryOperation{UnaryKind::SignHalf, rd, rm, rotation, addend};
    case 0x06e00070: return UnaryOperation{UnaryKind::ZeroByte, rd, rm, rotation, addend};
    case 0x06f00070: return UnaryOperation{UnaryKind::ZeroHalf, rd, rm, rotation, addend};
    }
    switch (word & 0x0fff0ff0) {
    case 0x016f0f10: return UnaryOperation{UnaryKind::CountLeadingZeros, rd, rm};
    case 0x06bf0f30: return UnaryOperation{UnaryKind::ReverseBytes, rd, rm};
    case 0x06bf0fb0: return UnaryOperation{UnaryKind::ReverseHalfwordBytes, rd, rm};
    case 0x06ff0fb0: return UnaryOperation{UnaryKind::ReverseSignedHalfword, rd, rm};
    default: return {};
    }
}

inline void EmitUnary(const UnaryOperation& op, std::vector<Word>& code) {
    code.push_back(0xb9400004 | (op.rm << 10)); // ldr w4,[x0,#rm*4]
    if (op.rotation) code.push_back(0x13840084 | (op.rotation << 10)); // ror w4,w4,#rotation
    switch (op.kind) {
    case UnaryKind::SignByte: code.push_back(0x13001c84); break;
    case UnaryKind::SignHalf: code.push_back(0x13003c84); break;
    case UnaryKind::ZeroByte: code.push_back(0x53001c84); break;
    case UnaryKind::ZeroHalf: code.push_back(0x53003c84); break;
    case UnaryKind::CountLeadingZeros: code.push_back(0x5ac01084); break; // clz w4,w4
    case UnaryKind::ReverseBytes: code.push_back(0x5ac00884); break; // rev w4,w4
    case UnaryKind::ReverseHalfwordBytes:
    case UnaryKind::ReverseSignedHalfword:
        code.push_back(0x5ac00484); // rev16 w4,w4
        if (op.kind == UnaryKind::ReverseSignedHalfword) code.push_back(0x13003c84); // sxth w4,w4
        break;
    }
    if (op.addend != 15) {
        code.push_back(0xb9400003 | (op.addend << 10)); // ldr w3,[x0,#rn*4]
        code.push_back(0x0b030084); // add w4,w4,w3
    }
    code.push_back(0xb9000004 | (op.rd << 10)); // str w4,[x0,#rd*4]
}

inline void LoadOperand(std::vector<Word>& code, Word dest, Word source, Word pc) {
    if (source == 15) LoadConstant(code, dest, pc + 8);
    else code.push_back(0xb9400000 | (source << 10) | dest);
}

inline void Emit(const Operation& op, Word pc, std::vector<Word>& code) {
    // x0 = registers, x1 = CPSR, w2 = maximum guest instruction count.
    // w3/w4 hold data operands, w5 holds the old CPSR, w6/w7 are temporaries.
    const Word id = op.opcode;
    const bool arithmetic = (id >= 2 && id <= 7) || id == 10 || id == 11;
    const bool with_carry = id == 5 || id == 6 || id == 7;
    const bool rrx = !op.immediate && !op.register_shift && op.shift_kind == 3 && !op.shift_count;
    if (op.set_flags || with_carry || rrx) code.push_back(0xb9400025); // ldr w5,[x1]
    if (id != 13 && id != 15) LoadOperand(code, 3, op.rn, pc);
    if (op.immediate) LoadConstant(code, 4, op.operand);
    else LoadOperand(code, 4, op.operand, pc);

    // In logical S instructions C is the last bit shifted out of the *unshifted*
    // operand. Unrotated immediates and LSL #0 preserve the incoming C flag.
    if (!arithmetic && op.set_flags && !op.register_shift) {
        std::optional<Word> carry_bit;
        if (op.immediate) {
            if (op.rotated_immediate) carry_bit = 31;
        } else if (op.shift_kind == 0) {
            if (op.shift_count) carry_bit = 32 - op.shift_count;
        } else {
            carry_bit = rrx ? 0 : (op.shift_count ? op.shift_count - 1 : 31);
        }
        if (carry_bit) {
            const Word bit = *carry_bit;
            code.push_back(0x53000087 | (bit << 16) | (bit << 10)); // ubfx w7,w4,#bit,#1
        }
    }
    if (op.register_shift) {
        // A32 uses the low eight bits of Rs. A64's variable shifts use five,
        // so handle zero, exactly 32 and larger shifts explicitly.
        code.push_back(0xb9400006 | (op.shift_count << 10)); // ldr w6,[x0,#Rs]
        code.push_back(0x53001cc6); // uxtb w6,w6
        const bool carry = op.set_flags && !arithmetic;
        if (carry) code.push_back(0x531d74a7); // old guest carry -> w7
        const auto zero = code.size();
        code.push_back(0); // cbz w6,done
        if (carry) {
            if (op.shift_kind == 0) {
                code.push_back(0x4b0603e7); // neg w7,w6
                code.push_back(0x1ac72487); // lsrv w7,w4,w7 (bit 32-Rs)
            } else {
                code.push_back(0x510004c7); // sub w7,w6,#1
                code.push_back(0x1ac72487); // lsrv w7,w4,w7 (bit Rs-1)
            }
        }
        if (op.shift_kind != 3) {
            code.push_back(0x710080df); // cmp w6,#32
            if (carry) {
                if (op.shift_kind == 2) code.push_back(0x531f7c88); // sign bit
                code.push_back(0x1a8090e7 | ((op.shift_kind == 2 ? 8u : 31u) << 16)); // csel w7,w7,sign/zero,ls
            }
            code.push_back(0x1ac62088 | (op.shift_kind << 10)); // variable shift -> w8
            if (op.shift_kind == 2) code.push_back(0x131f7c84); // asr w4,w4,#31
            code.push_back(0x1a803104 | ((op.shift_kind == 2 ? 4u : 31u) << 16)); // csel w4,w8,sign/zero,lo
        } else {
            code.push_back(0x1ac62c84); // rorv w4,w4,w6
        }
        code[zero] = 0x34000006 | (Word(code.size() - zero) << 5);
    } else if (!op.immediate) {
        if (rrx) {
            code.push_back(0x531d74a6); // ubfx w6,w5,#29,#1
            code.push_back(0x53017c84); // lsr w4,w4,#1
            code.push_back(0x2a067c84); // orr w4,w4,w6,lsl #31
        } else if (op.shift_kind == 1 && op.shift_count == 0) {
            code.push_back(0x2a1f03e4); // mov w4,wzr (A32 LSR #32)
        } else if (op.shift_kind || op.shift_count) {
            const Word count = op.shift_count ? op.shift_count : 31;
            code.push_back(0x2a0403e4 | (op.shift_kind << 22) | (count << 10));
        }
    }
    if (with_carry) code.push_back(0xd51b4205); // msr NZCV,x5
    constexpr Word operations[] = {
        0x0a040063, 0x4a040063, 0x4b040063, 0x4b030083, // AND, EOR, SUB, RSB
        0x0b040063, 0x1a040063, 0x5a040063, 0x5a030083, // ADD, ADC, SBC, RSC
        0x0a040063, 0x4a040063, 0x4b040063, 0x0b040063, // TST, TEQ, CMP, CMN
        0x2a040063, 0x2a0403e3, 0x0a240063, 0x2a2403e3, // ORR, MOV, BIC, MVN
    };
    code.push_back(operations[id] | (op.set_flags && arithmetic ? 0x20000000 : 0));
    if (op.set_flags) {
        if (arithmetic) {
            code.push_back(0xd53b4206); // mrs x6,NZCV
            code.push_back(0x33006ca6); // bfxil w6,w5,#0,#28 (retain CPSR control bits)
        } else {
            if (op.immediate ? op.rotated_immediate : op.register_shift || op.shift_count || op.shift_kind)
                code.push_back(0x330300e5); // bfi w5,w7,#29,#1
            code.push_back(0x6a03007f); // tst w3,w3
            code.push_back(0xd53b4206); // mrs x6,NZCV
            code.push_back(0x330074a6); // bfxil w6,w5,#0,#30 (retain C, V and control bits)
        }
        code.push_back(0xb9000026); // str w6,[x1]
    }
    if (id < 8 || id > 11) code.push_back(0xb9000003 | (op.rd << 10));
}

inline bool IsArmNop(Word word) {
    // ARM11 PLD (immediate) is a non-faulting cache hint.
    return ((word >> 28) < 15 && (word & 0x0fffffff) == 0x0320f000) ||
           (word & 0xff70f000) == 0xf550f000;
}

inline bool IsDirectBranch(Word word) {
    return (word >> 28) < 15 && (word & 0x0e000000) == 0x0a000000;
}

inline Word BranchTarget(Word pc, Word word) {
    Word displacement = (word & 0xffffff) << 2;
    if (displacement & (1u << 25)) displacement |= 0xfc000000;
    return pc + 8 + displacement;
}

inline bool IsLinkReturn(Word word) {
    const Word opcode = word & 0x0fffffff;
    // Both return forms reach the same aligned ARM continuation carved out by BL.
    return (word >> 28) < 15 && (opcode == 0x012fff1e || opcode == 0x01a0f00e);
}

struct LinkRestore {
    BlockTransfer transfer;
    bool immediate_return;
};

inline bool IsStackLinkRestore(Word word) {
    if ((word >> 28) == 15) return false;
    // LDMIA sp!,{...,lr} (without sp or pc) or LDR lr,[sp],#4.
    return (word & 0x0fffe000) == 0x08bd4000 || (word & 0x0fffffff) == 0x049de004;
}

template<class Read>
inline std::optional<LinkRestore> SavedLinkEpilogue(Word base, std::size_t size, std::size_t i, Read read) {
    const Word word = read(i);
    if ((word >> 28) != 14 || !IsStackLinkRestore(word)) return {};
    if (i + 1 >= size) return {};
    const Word next = read(i + 1);
    bool immediate = (next >> 28) == 14 && IsLinkReturn(next);
    if ((next & 0xff000000) == 0xea000000) {
        const Word target = BranchTarget(base + Word(4 * (i + 1)), next);
        if (target < base || (target - base) / 4 >= size) return {};
        const Word destination = read((target - base) / 4);
        immediate = (destination >> 28) == 14 && IsLinkReturn(destination);
    } else if (!immediate && ((next & 0xfffffff0) != 0xe12fff10 || (next & 15) == 15)) {
        return {};
    }
    // A tail-called function may consume LR as ordinary data. Guard it at the
    // actual return, or at the reload when the next operation is a proven return.
    return LinkRestore{{13, word == 0xe49de004 ? 1u << 14 : word & 0xffffu, false, true, true, true},
                       immediate};
}

inline bool IsLiteralBranch(Word word) {
    // LDR{cond} pc,[pc,#+/-imm12], word-sized, immediate and without writeback.
    return (word >> 28) < 15 && (word & 0x0f7ff000) == 0x051ff000;
}

struct LiteralBranch {
    Word address, target;
};

template<class Read>
inline std::optional<LiteralBranch> ResolveLiteralBranch(Word base, std::size_t words,
                                                         Word pc, Word instruction, Read read) {
    if (!IsLiteralBranch(instruction)) return {};
    const Word displacement = instruction & 4095;
    const Word address = pc + 8 + ((instruction & (1u << 23)) ? displacement : 0u - displacement);
    const auto in_text = [&](Word location) {
        return !(location & 3) && location >= base && (location - base) / 4 < words;
    };
    if (!in_text(address)) return {};
    const Word target = read((address - base) / 4);
    if (!in_text(target)) return {};
    return LiteralBranch{address, target};
}

inline bool IsIndexedBranch(Word word) {
    return (word & 0xfffffff0) == 0x379ff100 && (word & 15) != 15; // LDRLO pc,[pc,Rm,LSL #2]
}

constexpr Word MaxDispatchSetup = 8;

struct JumpTable {
    Word count, setup_words;
};

// Only skip instructions whose normal completion preserves both CPSR.NZCV and
// the GPR used to index the table. VFP comparisons set FPSCR, not CPSR.
inline bool PreservesTableBound(Word word, Word index_reg) {
    if (IsArmNop(word)) return true;
    if (const auto op = Decode(word))
        return !op->set_flags && op->rd != index_reg;
    if (const auto op = DecodeUnary(word))
        return op->rd != index_reg;
    if (const auto mem = DecodeTransfer(word))
        return (!mem->write_back || mem->rn != index_reg) &&
               (!mem->Loads() || (mem->rd != index_reg && (mem->slot != 9 || mem->rd + 1 != index_reg)));
    if (const auto stack = DecodeVfpStack(word))
        return !stack->write_back || stack->base != index_reg;
    return DecodeVfpMemoryTransfer(word) || DecodeVfpArithmetic(word) || DecodeVfpCompare(word);
}

template<class Read>
inline std::optional<JumpTable> ResolveJumpTable(Word base, std::size_t size, std::size_t at,
                                                  Word word, Read read, bool frame_lights) {
    if (!IsIndexedBranch(word) || at >= size || size - at < 3) return {};
    const Word reg = word & 15;
    for (Word back = 1; back <= MaxDispatchSetup && back <= at; ++back) {
        const Word setup = read(at - back);
        if (FrameLightSite(frame_lights, base + Word(4 * (at - back)), setup)) return {};
        if ((setup & 0xfffff000) == (0xe3500000 | (reg << 16))) {
            const Word count = std::rotr(setup & 255, int(((setup >> 8) & 15) * 2));
            if (!count || count > 4095 || count > size - at - 2) return {};
            for (Word j = 0; j < count; ++j) {
                const Word target = read(at + 2 + j);
                if ((target & 3) || target < base || (target - base) / 4 >= size) return {};
            }
            return JumpTable{count, back};
        }
        if (!PreservesTableBound(setup, reg)) return {};
    }
    return {};
}

inline bool IsRegisterBranch(Word word) {
    const Word op = word & 0x0ffffff0;
    return (word >> 28) < 15 && (word & 15) != 15 && !IsLinkReturn(word) &&
           (op == 0x012fff10 || op == 0x012fff30 || op == 0x01a0f000);
}

inline bool IsComputedAddBranch(Word word) {
    // ADD{cond} pc,Rn,Rm, without a shift or a flag write.
    return (word >> 28) < 15 && (word & 0x0ff0fff0) == 0x0080f000 &&
           ((word >> 16) & 15) != 15 && (word & 15) != 15;
}

struct DispatchTarget {
    Word address, setup_words;
};

template<class Read>
inline std::optional<DispatchTarget> ConstantBefore(Word base, std::size_t words, Word pc,
                                                    Word reg, Read read, bool frame_lights) {
    const auto in_text = [&](Word address) {
        return !(address & 3) && address >= base && (address - base) / 4 < words;
    };
    // Track constants through a short straight-line setup. A register is unknown
    // until defined here; the earliest contributing word must dominate the call.
    std::array<std::optional<DispatchTarget>, 16> regs{};
    const Word count = std::min(MaxDispatchSetup, (pc - base) / 4);
    for (Word back = count; back; --back) {
        const Word at = pc - 4 * back;
        const Word word = read((at - base) / 4);
        if (IsArmNop(word)) continue;
        regs[15] = DispatchTarget{at + 8, back};
        const bool always = (word >> 28) == 14;
        if (FrameLightSite(frame_lights, at, word)) {
            regs.fill({});
        } else if (const auto op = Decode(word)) {
            if (op->opcode >= 8 && op->opcode <= 11) continue; // tests only change flags
            std::optional<DispatchTarget> value;
            if (always && op->opcode == 13) {
                if (op->immediate) value = DispatchTarget{op->operand, back};
                else if (!op->register_shift && !op->shift_kind && !op->shift_count) value = regs[op->operand];
            } else if (always && op->immediate && (op->opcode == 4 || op->opcode == 2)) {
                value = regs[op->rn];
                if (value) value->address += op->opcode == 4 ? op->operand : 0u - op->operand;
            }
            regs[op->rd] = value;
        } else if (const auto mem = DecodeTransfer(word); mem && mem->slot == 1 &&
                   !mem->write_back && !mem->register_offset) {
            auto slot = regs[mem->rn];
            if (slot) slot->address += mem->add ? mem->offset : 0u - mem->offset;
            if (always && slot && in_text(slot->address)) {
                slot->address = read((slot->address - base) / 4);
                regs[mem->rd] = slot;
            } else {
                regs[mem->rd].reset();
            }
        } else {
            // Calls, other control transfers and unmodelled writes end the proof.
            regs.fill({});
        }
    }
    return regs[reg];
}

template<class Read>
inline std::optional<DispatchTarget> StaticDispatchTarget(Word base, std::size_t words, Word pc,
                                                          Word instruction, Read read, bool frame_lights) {
    if (!IsCreateThread(instruction) && !IsRegisterBranch(instruction)) return {};
    const auto target = ConstantBefore(base, words, pc, IsCreateThread(instruction) ? 1 : instruction & 15,
                                       read, frame_lights);
    if (!target || (target->address & 3) || target->address < base ||
        (target->address - base) / 4 >= words) return {};
    return target;
}

inline void GuardRegisterTarget(Word reg, Word target, std::vector<Word>& code) {
    // Guard the live register before modifying PC or LR, including BLX lr.
    code.push_back(0xb9400004 | (reg << 10)); // ldr w4,[x0,#Rm*4]
    LoadConstant(code, 5, target);
    code.push_back(0x6b05009f); // cmp w4,w5
    code.push_back(0x54000060); // b.eq matched
    code.push_back(0x52800000); // mov w0,#0
    code.push_back(0xd65f03c0); // ret
}

inline void EmitRegisterBranch(Word branch, Word target, std::vector<Word>& code) {
    GuardRegisterTarget(branch & 15, target, code);
    if (branch & 0x20) {
        code.push_back(0xb9403c03); // matched: load fallthrough PC
        code.push_back(0xb9003803); // str w3,[x0,#LR]
    }
    code.push_back(0xb9003c05); // str w5,[x0,#PC]
}

// Read the live destination before changing LR or invoking the kernel. x5 holds
// the first-launch permission map. x3 remains the NativeMemory bus for SVC.
inline void EmitCheckedDispatch(Word word, Word base, Word text_bytes, std::vector<Word>& code) {
    const bool thread = IsCreateThread(word);
    const Word reg = thread ? 1 : word & 15;
    code.push_back(0xb9400008 | (reg << 10)); // ldr w8,[x0,#reg*4]
    if (IsComputedAddBranch(word)) {
        code.push_back(0xb9400006 | (((word >> 16) & 15) << 10)); // ldr w6,[x0,#Rn*4]
        code.push_back(0x0b060108); // add w8,w8,w6
    }
    LoadConstant(code, 6, base);
    code.push_back(0x4b060106); // sub w6,w8,w6
    LoadConstant(code, 7, text_bytes);
    code.push_back(0x6b0700df); // cmp w6,w7
    const auto outside = code.size();
    code.push_back(0); // b.hs failed
    code.push_back(0x7200051f); // tst w8,#3
    const auto unaligned = code.size();
    code.push_back(0); // b.ne failed
    const auto no_map = code.size();
    code.push_back(0); // cbz x5,failed
    code.push_back(0x53027cc6); // lsr w6,w6,#2
    code.push_back(0x386648a6); // ldrb w6,[x5,w6,uxtw]
    const auto missing = code.size();
    code.push_back(0); // tbz w6,#required_bit,failed
    if (thread) {
        EmitKernelService(8, code);
    } else {
        if (word & 0x20) {
            code.push_back(0xb9403c07); // ldr w7,[x0,#PC] (installed fallthrough)
            code.push_back(0xb9003807); // str w7,[x0,#LR]
        }
        code.push_back(0xb9003c08); // str w8,[x0,#PC]
        code.push_back(0x52800020); // mov w0,#1
        code.push_back(0xd65f03c0); // ret
    }
    const auto failed = code.size();
    code[outside] = 0x54000002 | (Word(failed - outside) << 5);
    code[unaligned] = 0x54000001 | (Word(failed - unaligned) << 5);
    code[no_map] = 0xb4000005 | (Word(failed - no_map) << 5);
    code[missing] = 0x36000006 | (Word(thread) << 19) | (Word(failed - missing) << 5);
    code.push_back(0x52800000); // mov w0,#0
    code.push_back(0xd65f03c0); // ret
}

inline void EmitLiteralBranch(LiteralBranch branch, std::vector<Word>& code,
                              Word index_reg = 0, std::span<const Word> table = {}) {
    // A literal is guest data. Read it through the process's normal memory
    // permissions and commit PC only if it still holds the preflighted target.
    constexpr auto slot = offsetof(NativeMemory, access) / sizeof(void*) + 1; // LoadWord
    const auto missing_bus = code.size();
    code.push_back(0); // cbz x3,failed
    code.push_back(0xf9400070 | (slot << 10)); // ldr x16,[x3,#LoadWord]
    const auto missing_read = code.size();
    code.push_back(0); // cbz x16,failed
    std::size_t bad_index{}, table_adr{};
    if (!table.empty()) {
        code.push_back(0xb9400008 | (index_reg << 10)); // live index
        code.push_back(0x7100011f | (Word(table.size()) << 10));
        bad_index = code.size();
        code.push_back(0); // b.hs failed
        table_adr = code.size();
        code.push_back(0); // adr x7,expected_targets
        code.push_back(0xb86858e6); // ldr w6,[x7,w8,uxtw #2]
    }
    code.push_back(0xd10083ff); // sub sp,sp,#32
    code.push_back(0xa9017bf3); // stp x19,x30,[sp,#16]
    code.push_back(0xaa0003f3); // mov x19,x0 (register file)
    code.push_back(0xf9400060); // ldr x0,[x3] (memory context)
    LoadConstant(code, 1, branch.address);
    if (!table.empty()) {
        code.push_back(0x0b080821); // add w1,w1,w8,lsl #2
        code.push_back(0xb9000be6); // save preflighted target across the memory callback
    }
    code.push_back(0x910003e2); // mov x2,sp (result word)
    code.push_back(0xaa1f03e3); // mov x3,xzr (no writeback)
    code.push_back(0x2a1f03e4); // mov w4,wzr
    code.push_back(0xd63f0200); // blr x16
    const auto read_failed = code.size();
    code.push_back(0); // cbz w0,restore
    code.push_back(0xb94003e5); // ldr w5,[sp]
    if (table.empty()) LoadConstant(code, 6, branch.target);
    else code.push_back(0xb9400be6); // ldr w6,[sp,#8]
    code.push_back(0x6b0600bf); // cmp w5,w6
    code.push_back(0x1a9f17e0); // cset w0,eq
    code.push_back(0x34000040); // cbz w0,restore
    code.push_back(0xb9003e66); // str w6,[x19,#60] (PC)
    code[read_failed] = 0x34000000 | (static_cast<Word>(code.size() - read_failed) << 5);
    code.push_back(0xa9417bf3); // restore: ldp x19,x30,[sp,#16]
    code.push_back(0x910083ff); // add sp,sp,#32
    code.push_back(0xd65f03c0); // ret
    if (bad_index) code[bad_index] = 0x54000002 | (Word(code.size() - bad_index) << 5);
    code[missing_bus] = 0xb4000003 | (static_cast<Word>(code.size() - missing_bus) << 5);
    code[missing_read] = 0xb4000010 | (static_cast<Word>(code.size() - missing_read) << 5);
    code.push_back(0x52800000); // failed: mov w0,#0
    code.push_back(0xd65f03c0); // ret
    if (!table.empty()) {
        // All offsets are word aligned and bounded by the 12-bit case count.
        code[table_adr] = 0x10000007 | (Word(code.size() - table_adr) << 5);
        code.insert(code.end(), table.begin(), table.end());
    }
}

inline void EmitLinkReturn(Word base, Word size, std::vector<Word>& code) {
    code.push_back(0xb9403803); // ldr w3,[x0,#56]
    // x4 is the live module's byte-per-word map of prepared BL/BLX continuations.
    LoadConstant(code, 5, base);
    code.push_back(0x4b050065); // sub w5,w3,w5
    LoadConstant(code, 6, size);
    code.push_back(0x6b0600bf); // cmp w5,w6
    code.push_back(0x54000122); // b.hs failed (outside the text)
    code.push_back(0x7200047f); // tst w3,#3
    code.push_back(0x540000e1); // b.ne failed (Thumb or unaligned)
    code.push_back(0x53027ca5); // lsr w5,w5,#2
    code.push_back(0x38654885); // ldrb w5,[x4,w5,uxtw]
    code.push_back(0x34000085); // cbz w5,failed
    code.push_back(0xb9003c03); // str w3,[x0,#60]
    code.push_back(0x52800020); // mov w0,#1
    code.push_back(0xd65f03c0); // ret
    code.push_back(0x52800000); // failed: mov w0,#0
    code.push_back(0xd65f03c0); // ret
}

constexpr std::uint8_t CallbackPermit = 1, ThreadPermit = 2;

inline std::uint8_t AvailablePermits(std::span<const std::uint8_t> sites) {
    std::uint8_t permits = 0;
    for (const auto site : sites) {
        permits |= site;
        if (permits == (CallbackPermit | ThreadPermit)) break;
    }
    return permits;
}

class Module {
    friend class ModuleCache;

    // Zero denotes an uncovered guest word. Each nonzero entry packs a native
    // word offset and the number of guest instructions remaining in the block.
    static constexpr Word MaxBlock = 8;
    static constexpr Word LengthMask = 15;
    static constexpr std::size_t MaxTextSize = 16 * 1024 * 1024;
    static constexpr std::size_t MaxWordsPerInstruction = 80;

    struct Image {
        std::vector<Word> entries, regions;
        std::vector<std::uint8_t> cycles;
        std::vector<Word> code;
    };

    Word base{};
    bool frame_lights{};
    std::vector<std::uint8_t> return_sites;
#ifdef SARIA_COVERAGE_JIT
    // Diagnostic-only continuations, rebuilt on both cache hits and cold boots.
    std::vector<std::uint8_t> coverage_returns;
#endif
    std::vector<std::uint8_t> callback_sites;
    std::vector<Word> original;
    std::vector<Word> entries, regions;
    std::vector<std::uint8_t> cycles;
    void* mapping = MAP_FAILED;
    std::size_t bytes{};

    static bool ValidText(Word base, std::span<const std::uint8_t> text) {
        return (base & 3) == 0 && !text.empty() && text.size() % sizeof(Word) == 0 &&
               text.size() <= MaxTextSize && std::uint64_t(base) + text.size() <= (1ull << 32);
    }

    static Word TextWord(std::span<const std::uint8_t> text, std::size_t index) {
        Word word;
        std::memcpy(&word, text.data() + index * sizeof(Word), sizeof(word));
        return word;
    }

    // Link register-only blocks at preparation time. Memory, indirect transfers,
    // hooks and system operations remain boundaries. No calls into the runtime
    // inside a region. w2 is the budget, w10/w11 accumulate ticks/instructions.
    static void LinkRegions(Image& image, Word base, std::span<const std::uint8_t> text, bool lights) {
        constexpr Word limit = 32;
        auto& code = image.code;
        image.regions.resize(image.entries.size());
        for (std::size_t start = 0; start < image.entries.size();) {
            const Word pc = base + Word(start * 4);
            auto read = [&](Word i) { return TextWord(text, start + i); };
            Word n = 0;
            while (n < limit && start + n < image.entries.size() &&
                   (pc & 4095) + 4 * n < 4096 && image.entries[start + n]) {
                const Word w = read(n);
                if (!w || FrameLightSite(lights, pc + n * 4, w) ||
                    (!Decode(w) && !IsDirectBranch(w))) break;
                ++n;
            }
            if (n < 2) {
                ++start;
                continue;
            }
            std::array<bool, limit + 1> head{};
            std::array<std::size_t, limit> labels{};
            std::vector<std::pair<std::size_t, Word>> links;
            head[n] = true;
            for (Word j = 0; j < n; ++j) {
                if (j % 16 == 0) head[j] = true; // 16 * 255 fits an immediate
                if (!IsDirectBranch(read(j))) continue;
                head[j + 1] = true;
                const Word dest = (BranchTarget(pc + 4 * j, read(j)) - pc) / 4;
                if (dest < n) head[dest] = true;
            }
            const auto before = code.size();
            code.push_back(n);
            image.regions[start] = static_cast<Word>(code.size());
            code.push_back(0x5280000a);
            code.push_back(0x5280000b);
            auto leave = [&](Word next) {
                LoadConstant(code, 9, next);
                code.push_back(0xb9003c09); // str w9,[x0,#60]
                code.push_back(0xaa0b8140); // orr x0,x10,x11,lsl #32
                code.push_back(0xd65f03c0);
            };
            for (Word j = 0; j < n; ++j) {
                const Word addr = pc + j * 4, w = read(j), cond = w >> 28;
                if (head[j]) {
                    labels[j] = code.size();
                    Word end = j, cost = 0;
                    do { cost += image.cycles[start + end++]; } while (!head[end]);
                    code.push_back(0x7100005f | (cost << 10)); // cmp w2,#cost
                    const auto guard = code.size();
                    code.push_back(0);
                    leave(addr);
                    code[guard] = 0x54000002 | (Word(code.size() - guard) << 5); // b.hs
                    code.push_back(0x51000042 | (cost << 10));
                    code.push_back(0x1100014a | (cost << 10));
                    code.push_back(0x1100016b | ((end - j) << 10));
                }
                std::size_t skip{};
                if (cond < 14) {
                    code.push_back(0xb9400029);
                    code.push_back(0xd51b4209);
                    skip = code.size();
                    code.push_back(0);
                }
                if (IsDirectBranch(w)) {
                    if (w & (1u << 24)) {
                        LoadConstant(code, 9, addr + 4);
                        code.push_back(0xb9003809);
                    }
                    const Word target = BranchTarget(addr, w);
                    const Word dest = (target - pc) / 4;
                    if (dest < n) {
                        links.emplace_back(code.size(), dest);
                        code.push_back(0);
                    } else leave(target);
                } else {
                    Emit(*Decode(w), addr, code);
                }
                if (cond < 14)
                    code[skip] = 0x54000000 | (Word(code.size() - skip) << 5) | (cond ^ 1);
            }
            leave(pc + n * 4);
            for (const auto& [site, dest] : links)
                code[site] = 0x14000000 | (Word(labels[dest] - site) & 0x03ffffff);
            if (code.size() > MaxWordsPerInstruction * image.entries.size()) {
                code.resize(before);
                image.regions[start] = 0;
                break;
            }
            start += n;
        }
    }

    static Image Compile(Word base, std::span<const std::uint8_t> text, bool frame_lights) {
        Image image;
        image.entries.resize(text.size() / sizeof(Word));
        image.cycles.resize(image.entries.size());
        const auto read = [&](std::size_t i) { return TextWord(text, i); };
        for (std::size_t i = 0; i < image.entries.size();) {
            const auto first = i;
            while (i < image.entries.size() && i - first < MaxBlock) {
                const Word word = read(i);
                const Word condition = word >> 28;
                const bool branch = IsDirectBranch(word);
                const auto op = Decode(word);
                const auto status = DecodeStatusRegister(word);
                const auto dsp = DecodeDsp(word);
                const auto product = DecodeMultiply(word);
                const auto unary = DecodeUnary(word);
                const auto transfer = DecodeTransfer(word);
                const Word pc = base + static_cast<Word>(i * sizeof(Word));
                const auto table = ResolveJumpTable(base, image.entries.size(), i, word, read, frame_lights);
                const auto literal = ResolveLiteralBranch(base, image.entries.size(), pc, word, read);
                const auto target = StaticDispatchTarget(base, image.entries.size(), pc, word, read, frame_lights);
                const auto light = FrameLightSite(frame_lights, pc, word);
                const auto multiple = DecodeBlockTransfer(word);
                const auto saved_lr = SavedLinkEpilogue(base, image.entries.size(), i, read);
                const bool link_return = IsLinkReturn(word);
                const auto returning_service = DecodeReturningService(word);
                const auto exit_service = DecodeExitService(word);
                const auto vfp = DecodeVfpTransfer(word);
                const auto vfp_memory = DecodeVfpMemoryTransfer(word);
                const auto vfp_stack = DecodeVfpStack(word);
                const auto tls = DecodeThreadTls(word);
                const auto exclusive = DecodeExclusiveWord(word);
                const auto barrier = NativeArm11Barrier(word);
                const auto fp_math = DecodeVfpArithmetic(word);
                const auto fp_compare = DecodeVfpCompare(word);
                const bool nop = IsArmNop(word);
                const bool indirect = IsRegisterBranch(word) || IsComputedAddBranch(word) || IsCreateThread(word);
                const bool terminal = branch || indirect || target || exit_service || literal || table || transfer || multiple ||
                                      light || link_return || returning_service || vfp || vfp_memory || fp_compare ||
                                      vfp_stack || tls || exclusive || fp_math;
                if ((!op && !product && !dsp && !status && !unary && !nop && !barrier && !terminal) || (terminal && first != i)) break;

                // The same nominal cost applies to every execution of this word.
                // Additional kernel service costs are charged by their handlers.
                const auto cost = Core::TicksForInstruction(false, word);
                if (!cost || cost > UINT8_MAX) return {};
                image.cycles[i] = static_cast<std::uint8_t>(cost);
                auto& code = image.code;
                image.entries[i] = static_cast<Word>(code.size()) << 4;
                std::size_t guard{};
                if (condition < 14) {
                    code.push_back(0xb9400029); // ldr w9,[x1]
                    code.push_back(0xd51b4209); // msr NZCV,x9
                    guard = code.size();
                    code.push_back(0); // b.<inverse condition> after body
                }
                if (branch) {
                    // Dispatch installs the fall-through PC before calling an entry.
                    if (word & (1u << 24)) {
                        code.push_back(0xb9403c03); // ldr w3,[x0,#60]
                        code.push_back(0xb9003803); // str w3,[x0,#56] (LR)
                    }
                    const Word target = BranchTarget(pc, word);
                    code.push_back(0x52800003 | ((target & 65535) << 5));
                    code.push_back(0x72a00003 | ((target >> 16) << 5));
                    code.push_back(0xb9003c03); // str w3,[x0,#60]
                } else if (target && IsCreateThread(word)) {
                    GuardRegisterTarget(1, target->address, code);
                    EmitKernelService(8, code);
                } else if (target) {
                    EmitRegisterBranch(word, target->address, code);
                } else if (indirect) {
                    EmitCheckedDispatch(word, base, static_cast<Word>(text.size()), code);
                } else if (exit_service) {
                    EmitKernelService(*exit_service, code);
                } else if (table) {
                    std::vector<Word> targets(table->count);
                    for (Word j = 0; j < table->count; ++j) targets[j] = read(i + 2 + j);
                    EmitLiteralBranch({pc + 8, 0}, code, word & 15, targets);
                } else if (literal) {
                    EmitLiteralBranch(*literal, code);
                } else if (link_return) {
                    EmitLinkReturn(base, static_cast<Word>(text.size()), code);
                } else if (light) {
                    EmitFrameLight(*light, code);
                } else if (returning_service) {
                    EmitKernelService(*returning_service, code);
                } else if (vfp) {
                    EmitVfpTransfer(*vfp, code);
                } else if (vfp_memory) {
                    EmitVfpMemoryTransfer(*vfp_memory, pc, code);
                } else if (vfp_stack) {
                    EmitVfpStack(*vfp_stack, code);
                } else if (tls) {
                    EmitThreadTls(*tls, code);
                } else if (exclusive) {
                    EmitExclusiveWord(*exclusive, code);
                } else if (fp_math) {
                    EmitVfpArithmetic(*fp_math, code);
                } else if (fp_compare) {
                    EmitVfpCompare(*fp_compare, code);
                } else if (saved_lr) {
                    EmitBlockTransfer(saved_lr->transfer, base, static_cast<Word>(image.entries.size()),
                                      code, saved_lr->immediate_return);
                } else if (multiple) {
                    EmitBlockTransfer(*multiple, base, static_cast<Word>(image.entries.size()), code);
                } else if (transfer) {
                    EmitTransfer(*transfer, pc, code);
                } else if (unary) {
                    EmitUnary(*unary, code);
                } else if (status) {
                    EmitStatusRegister(*status, code);
                } else if (dsp) {
                    EmitDsp(*dsp, code);
                } else if (product) {
                    EmitMultiply(*product, code);
                } else if (nop) {
                    code.push_back(0xd503201f); // nop
                } else if (barrier) {
                    code.push_back(*barrier);
                } else {
                    Emit(*op, pc, code);
                }
                if (condition < 14) {
                    const auto offset = static_cast<Word>(code.size() - guard);
                    code[guard] = 0x54000000 | (offset << 5) | (condition ^ 1);
                }
                ++i;
                if (terminal) break;
                // Exit between guest instructions when the scheduler requests a short prefix.
                code.push_back(0x51000442); // sub w2,w2,#1
                code.push_back(0x35000062); // cbnz w2,+12
                code.push_back(0x52800020); // mov w0,#1
                code.push_back(0xd65f03c0); // ret
            }
            if (i == first) {
                ++i;
                continue;
            }
            image.code.push_back(0x52800020); // mov w0,#1
            image.code.push_back(0xd65f03c0); // ret
            for (auto j = first; j < i; ++j)
                image.entries[j] |= static_cast<Word>(i - j);
        }
        LinkRegions(image, base, text, frame_lights);
        return image;
    }

    static bool ValidEntries(const Image& image) {
        if (image.regions.size() != image.entries.size() || image.cycles.size() != image.entries.size()) return false;
        Word remaining = 0;
        Word previous_offset = 0;
        bool saw_entry = false;
        for (std::size_t i = 0; i < image.entries.size(); ++i) {
            if (const Word offset = image.regions[i]) {
                if (offset >= image.code.size() || !image.entries[i]) return false;
                const Word n = image.code[offset - 1];
                if (n < 2 || n > 32 || n > image.entries.size() - i) return false;
            }
            const Word entry = image.entries[i];
            const Word length = entry & LengthMask;
            if ((length == 0) != (image.cycles[i] == 0)) return false;
            const Word offset = entry >> 4;
            if (remaining && length != remaining) return false;
            if (!length) {
                if (offset) return false;
                continue;
            }
            if (length > MaxBlock || offset >= image.code.size()) return false;
            if (saw_entry) {
                if (offset <= previous_offset) return false;
                if (!remaining && image.code[offset - 1] != 0xd65f03c0) return false;
            } else if (offset != 0) {
                return false;
            }
            remaining = length - 1;
            previous_offset = offset;
            saw_entry = true;
        }
        return saw_entry && !remaining && image.code.back() == 0xd65f03c0;
    }

    // Only freshly compiled images and images from the private cache enter here.
    static std::shared_ptr<Module> Install(Word base, std::span<const std::uint8_t> text,
                                           Image image, bool frame_lights,
                                           std::vector<std::uint8_t> return_sites,
                                           std::vector<std::uint8_t> callback_sites) {
        if (image.entries.size() != text.size() / sizeof(Word) || !ValidEntries(image)) return {};
        if (return_sites.size() != image.entries.size() || callback_sites.size() != image.entries.size()) return {};
        for (std::size_t i = 0; i < return_sites.size(); ++i) {
            if (return_sites[i] > 1 || (callback_sites[i] & ~(CallbackPermit | ThreadPermit))) return {};
            if ((return_sites[i] || callback_sites[i]) && !image.entries[i]) return {};
        }
        auto result = std::make_shared<Module>();
        result->return_sites = std::move(return_sites);
        result->callback_sites = std::move(callback_sites);
        result->base = base;
        result->frame_lights = frame_lights;
        result->original.resize(image.entries.size());
        std::memcpy(result->original.data(), text.data(), text.size());
        result->regions = std::move(image.regions);
        result->entries = std::move(image.entries);
        result->cycles = std::move(image.cycles);
#ifdef SARIA_COVERAGE_JIT
        result->coverage_returns = result->return_sites;
        for (const auto& edge : FoldReturns) {
            if (result->HasEntry(edge.pc) && result->HasEntry(edge.target) &&
                result->original[(edge.pc - base) / 4] == edge.op)
                result->coverage_returns[(edge.target - base) / 4] = 1;
        }
#endif
        result->bytes = image.code.size() * sizeof(Word);
        result->mapping = mmap(nullptr, result->bytes, PROT_READ | PROT_WRITE,
                               MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (result->mapping == MAP_FAILED) return {};
        std::memcpy(result->mapping, image.code.data(), result->bytes);
        auto* start = static_cast<char*>(result->mapping);
        __builtin___clear_cache(start, start + result->bytes);
        if (mprotect(start, result->bytes, PROT_READ | PROT_EXEC) != 0) return {};
        return result;
    }

    struct Path {
        Word pc, from;
        bool known_link, called;
        Word straight, function_entry, caller, link_origin;
    };

    // The launch check and the diagnostic survey use the same instruction and target rules.
    template<class Read, class Enqueue, class MarkReturn>
    static const char* InspectWord(Word base, std::size_t size, bool frame_lights, Read& get_word,
                                   const Path& path, Enqueue enqueue, MarkReturn mark_return,
                                   std::uint8_t permits = 0) {
        const bool checked_callbacks = permits & CallbackPermit;
        const Word pc = path.pc, straight = path.straight;
        const std::size_t index = (pc - base) / 4;
        const Word word = get_word(index);
        bool known_link = path.known_link;
        const bool called = path.called;
        const bool conditional = (word >> 28) != 14;
        if (FrameLightSite(frame_lights, pc, word) == 1u) {
            enqueue(FrameLights::AllocatePC + 12, known_link, called);
            return nullptr;
        }
        const bool direct = IsDirectBranch(word);
        const auto setup = StaticDispatchTarget(base, size, pc, word, get_word, frame_lights);
        if (setup && setup->setup_words > straight)
            return "The incoming path bypasses the target address setup.";
        if (direct || IsRegisterBranch(word)) {
            const bool call = word & (direct ? 1u << 24 : 0x20u);
            if (direct || setup) {
                const Word target = direct ? BranchTarget(pc, word) : setup->address;
                enqueue(target, call || known_link, call || called, false, call);
            } else if (!checked_callbacks || (!call && !called)) {
                // Live BX/BLX targets must pass the frozen callback map in native code.
                // Tail dispatch needs an incoming frame. Any subsequent LR return checks
                // its live value against the module's prepared call continuations.
                return "The register branch target could not be resolved.";
            }
            if (call) {
                if (index + 1 < size) mark_return(index + 1);
                enqueue(pc + 4, true, called);
            }
            if (!conditional) return nullptr;
        } else if (IsComputedAddBranch(word)) {
            if (!checked_callbacks || !called)
                return "The computed branch has no verified callback destination set.";
            if (!conditional) return nullptr;
        } else if (IsCreateThread(word)) {
            // A new thread starts without its creator's link register or call stack.
            if (setup) enqueue(setup->address, false, false, false, true);
            else if (!(permits & ThreadPermit)) return "The thread entry address could not be resolved.";
        } else if (DecodeExitService(word)) {
            // Neither a process exit nor a thread exit returns to this instruction stream.
            if (!conditional) return nullptr;
        } else if (IsIndexedBranch(word)) {
            const auto table = ResolveJumpTable(base, size, index, word, get_word, frame_lights);
            if (!table || straight < table->setup_words)
                return "The jump table lacks a dominating compare or verified targets.";
            for (Word j = 0; j < table->count; ++j) enqueue(get_word(index + 2 + j), known_link, called);
        } else if (IsLiteralBranch(word)) {
            const auto literal = ResolveLiteralBranch(base, size, pc, word, get_word);
            if (!literal) return "The literal branch target could not be resolved.";
            enqueue(literal->target, known_link, called);
            if (!conditional) return nullptr;
        } else if (IsLinkReturn(word)) {
            // A called frame may compute or restore LR through an untracked path.
            // In closed callback mode the emitted return always validates the actual
            // LR against prepared call continuations before changing PC.
            if (!known_link && !(checked_callbacks && called))
                return "The link register has no verified return address.";
            if (!conditional) return nullptr;
        } else if (IsStackLinkRestore(word)) {
            // A called function may restore LR well before its return or tail call.
            // BX/MOV PC,LR still checks its value against the prepared call continuations.
            // If the reload is predicated, its skipped path retains the incoming LR.
            known_link = called && (!conditional || known_link);
        } else if (word == 0xe1a0e00f && index + 1 < size &&
                   (get_word(index + 1) & 0xff000000) == 0xea000000) {
            // MOV lr,pc; B callee. LR receives the address after the pair.
            // A separate edge to the B itself still needs its own link proof.
            const Word callee = BranchTarget(pc + 4, get_word(index + 1));
            if (index + 2 < size) mark_return(index + 2);
            enqueue(callee, true, true, false, true);
            enqueue(pc + 8, true, called);
            return nullptr;
        } else if (const auto op = Decode(word)) {
            if (op->rd == 14 && (op->opcode < 8 || op->opcode > 11)) known_link = false;
        } else if (const auto unary = DecodeUnary(word)) {
            if (unary->rd == 14) known_link = false;
        } else if (const auto status = DecodeStatusRegister(word)) {
            if (!status->write && status->reg == 14) known_link = false;
        } else if (const auto dsp = DecodeDsp(word)) {
            if (dsp->dst == 14) known_link = false;
        } else if (const auto product = DecodeMultiply(word)) {
            if (product->dst == 14 || (product->kind != Product::Low && product->addend == 14))
                known_link = false;
        } else if (const auto transfer = DecodeTransfer(word)) {
            if ((transfer->rn == 14 && transfer->write_back) ||
                (transfer->rd == 14 && transfer->Loads())) known_link = false;
        } else if (const auto multiple = DecodeBlockTransfer(word)) {
            if (multiple->ReturnsFromStack()) {
                if (!called) return "A stack return has no verified caller.";
                if (!conditional) return nullptr;
            }
            if ((multiple->base == 14 && multiple->write_back) ||
                (multiple->load && (multiple->registers & (1u << 14)))) known_link = false;
        } else if (const auto vfp = DecodeVfpTransfer(word)) {
            if (vfp->WritesLink()) known_link = false;
        } else if (const auto stack = DecodeVfpStack(word)) {
            if (stack->write_back && stack->base == 14) known_link = false;
        } else if (const auto tls = DecodeThreadTls(word)) {
            if (*tls == 14) known_link = false;
        } else if (const auto exclusive = DecodeExclusiveWord(word)) {
            if (exclusive->kind != ExclusiveKind::Clear && exclusive->result == 14) known_link = false;
        } else if (!IsArmNop(word) && !NativeArm11Barrier(word) &&
                   !DecodeVfpMemoryTransfer(word) &&
                   !DecodeReturningService(word) && !DecodeVfpArithmetic(word) && !DecodeVfpCompare(word)) {
            return "The ARM instruction is unsupported.";
        }
        enqueue(pc + 4, known_link, called, true);
        return nullptr;
    }

    // A pointer in initialized data suggests an entry, but cannot certify its body.
    // Build the union of candidate CFGs once. Propagate every failing state back
    // through the graph, including cycles, before admitting any candidate. An
    // indirect edge is closed by the native guard to this same set of callable
    // roots. All unconditional successors, both sides of conditional transfers,
    // and call continuations must pass. This never assumes where a live vtable
    // pointer points, and does not generate code when a callback is invoked.
    template<class Read>
    static std::vector<std::uint8_t> ClassifyCandidates(Word base, std::size_t size,
            bool frame_lights, Read read, std::span<const Word> candidates,
            std::span<const Word> native_entries, std::uint8_t permits) {
        std::vector<std::uint8_t> sites(size);
        if (candidates.empty()) return sites;
        constexpr Word none = UINT32_MAX;
        static_assert(MaxDispatchSetup < 16 && MaxTextSize / 4 < (1u << 26));
        struct Node { Word key, first_predecessor = none; bool failed = false; };
        struct Edge { Word predecessor, next; };
        std::unordered_map<Word, Word> ids;
        std::vector<Node> nodes;
        std::vector<Edge> edges;
        std::vector<Word> rejected;
        auto vertex = [&](Word pc, bool link, bool called, Word straight) {
            const Word key = (((pc - base) / 4) << 6) | (Word(called) << 5) | (Word(link) << 4) | straight;
            const Word next_id = static_cast<Word>(nodes.size());
            auto [it, inserted] = ids.emplace(key, next_id);
            if (inserted) nodes.push_back({key});
            return it->second;
        };
        auto inside = [&](Word pc) {
            return !(pc & 3) && pc >= base && (pc - base) / 4 < size;
        };
        struct Root { Word index, state; std::uint8_t permit; };
        std::vector<Root> roots;
        for (Word pc : candidates) {
            if (!inside(pc)) continue;
            const Word index = (pc - base) / 4;
            if (permits & CallbackPermit) roots.push_back({index, vertex(pc, true, true, 0), CallbackPermit});
            if (permits & ThreadPermit) roots.push_back({index, vertex(pc, false, false, 0), ThreadPermit});
        }
        auto reject = [&](Word id) {
            if (!nodes[id].failed) {
                nodes[id].failed = true;
                rejected.push_back(id);
            }
        };
        for (Word id = 0; id < nodes.size(); ++id) {
            const Word key = nodes[id].key, index = key >> 6;
            const Word pc = base + 4 * index;
            const Path state{pc, pc, bool(key & 16), bool(key & 32), key & 15, pc, pc, pc};
            auto edge = [&](Word target, bool link, bool called, bool fallthrough = false, bool = false) {
                if (!inside(target)) {
                    reject(id);
                    return;
                }
                const Word dest = vertex(target, link, called,
                    fallthrough ? std::min(state.straight + 1, MaxDispatchSetup) : 0);
                edges.push_back({id, nodes[dest].first_predecessor});
                nodes[dest].first_predecessor = static_cast<Word>(edges.size() - 1);
            };
            if ((!native_entries.empty() && !native_entries[index]) ||
                InspectWord(base, size, frame_lights, read, state, edge, [](std::size_t) {}, permits))
                reject(id);
        }
        while (!rejected.empty()) {
            const Word dest = rejected.back();
            rejected.pop_back();
            for (Word edge = nodes[dest].first_predecessor; edge != none; edge = edges[edge].next)
                reject(edges[edge].predecessor);
        }
        for (const auto& root : roots)
            if (!nodes[root.state].failed) sites[root.index] |= root.permit;
        return sites;
    }

    template<class Read>
    static std::vector<std::uint8_t> BuildCallbackSites(Word base, std::size_t size,
            bool frame_lights, Read read, std::span<const Word> candidates,
            std::span<const Word> native_entries) {
        // Dropping the last eligible new-thread root can also invalidate a
        // callback that invokes CreateThread. Recheck until both sets are closed.
        std::uint8_t permits = CallbackPermit | ThreadPermit;
        while (true) {
            auto sites = ClassifyCandidates(base, size, frame_lights, read, candidates, native_entries, permits);
            const auto available = AvailablePermits(sites);
            if (!available || available == permits) return sites;
            permits = available;
        }
    }

    // Every reachable BL contributes its continuation to the graph. A link return is
    // covered only when every incoming link is from a prepared call. Unknown LR
    // writes (including memory loads) invalidate that fact on the successor.
    template<class GetWord>
    static std::optional<Word> CheckPaths(Word base, Word entry, std::size_t size,
                                          bool frame_lights, GetWord get_word,
                                          std::span<const Word> native_entries = {},
                                          std::vector<std::uint8_t>* returns = nullptr,
                                          std::vector<CoverageFailure>* failures = nullptr,
                                          bool trace_past_failures = false,
                                          std::span<const Word> candidate_entries = {},
                                          std::span<const std::uint8_t> callbacks = {}) {
        if (returns) returns->assign(size, 0);
        // Per link/caller state, keep the shortest straight-line path seen.
        // A later edge entering halfway through an address setup must be checked again.
        constexpr std::uint8_t unseen = MaxDispatchSetup + 1;
        std::vector<std::array<std::uint8_t,4>> visited(trace_past_failures ? 0 : size, {unseen, unseen, unseen, unseen});
        // In a diagnostic walk an incoming path can bypass a setup while another
        // has the setup and reaches the target. Explore both outcomes.
        static_assert(MaxDispatchSetup < 16);
        std::vector<std::array<std::uint16_t,4>> diagnostic_visited(trace_past_failures ? size : 0);
        std::unordered_set<Word> reported;
        std::set<std::pair<Word, std::string_view>> diagnostic_findings;
        std::vector<Path> pending;
        const auto permits = AvailablePermits(callbacks);
        if (candidate_entries.empty()) {
            for (std::size_t i = 0; i < callbacks.size(); ++i) {
                if (!callbacks[i]) continue;
                const Word target = base + Word(4 * i);
                if (callbacks[i] & CallbackPermit)
                    pending.push_back({target, target, true, true, 0, target, target, target});
                if (callbacks[i] & ThreadPermit)
                    pending.push_back({target, target, false, false, 0, target, target, target});
            }
            pending.push_back({entry, entry, false, false, 0, entry, entry, entry});
        } else {
            // Scan callable entry candidates together using one visited map. No
            // return map or native entries are installed by this diagnostic mode.
            for (auto it = candidate_entries.rbegin(); it != candidate_entries.rend(); ++it)
                pending.push_back({*it, *it, true, true, 0, *it, *it, *it});
        }
        const auto visit = [&](Path path) -> const char* {
            const Word pc = path.pc;
            const auto enqueue = [&](Word target, bool link, bool in_call, bool fallthrough = false,
                                     bool entering = false) {
                pending.push_back({target, path.pc, link, in_call,
                                   fallthrough ? std::min(path.straight + 1, MaxDispatchSetup) : 0,
                                   entering ? target : path.function_entry,
                                   entering ? path.pc : path.caller,
                                   entering || (path.known_link && !link) ? path.pc : path.link_origin});
            };
            const auto index = static_cast<std::size_t>((pc - base) / 4);
            if (pc & 3) return "The target is not aligned for ARM code.";
            if (pc < base || index >= size) return "The target is outside the executable text.";
            const unsigned context = Word(path.known_link) + 2 * Word(path.called);
            if (trace_past_failures) {
                auto& seen = diagnostic_visited[index][context];
                const auto bit = std::uint16_t(1u << path.straight);
                if (seen & bit) return nullptr;
                seen |= bit;
            } else {
                auto& shortest = visited[index][context];
                if (shortest <= path.straight) return nullptr;
                shortest = static_cast<std::uint8_t>(path.straight);
            }
            if (!native_entries.empty() && !native_entries[index]) return "The native entry is missing.";
            return InspectWord(base, size, frame_lights, get_word, path, enqueue,
                               [&](std::size_t site) { if (returns) (*returns)[site] = 1; }, permits);
        };
        while (!pending.empty()) {
            const Path path = pending.back();
            pending.pop_back();
            if (const char* reason = visit(path)) {
                if (!failures) return path.pc;
                const bool fresh = trace_past_failures ? diagnostic_findings.emplace(path.pc, reason).second :
                                                         reported.insert(path.pc).second;
                if (fresh)
                    failures->push_back({path.pc, path.from, reason, path.function_entry, path.caller,
                                         path.link_origin});
                if (!trace_past_failures) continue;
                const auto index = (path.pc - base) / 4;
                if (path.pc < base || (path.pc & 3) || index >= size) {
                    // No word can be read at the rejected destination. Continue
                    // independently after the originating transfer if it is in text.
                    if (path.from >= base && !(path.from & 3) && (path.from - base) / 4 + 1 < size) {
                        const Word next = path.from + 4;
                        pending.push_back({next, path.from, false, false, 0, next, next, path.from});
                    }
                    continue;
                }
                if (index + 1 >= size) continue;
                const Word word = get_word(index);
                // For an unconditional transfer there is no actual fallthrough.
                // Start an independent speculative region immediately after it.
                const auto multiple = DecodeBlockTransfer(word);
                const bool restart = (word >> 28) == 14 &&
                    (IsLinkReturn(word) || IsLiteralBranch(word) ||
                     (IsRegisterBranch(word) && !(word & 0x20)) ||
                     (multiple && multiple->ReturnsFromStack()));
                const Word next = path.pc + 4;
                pending.push_back({next, path.pc, false, !restart && path.called, 0,
                                   restart ? next : path.function_entry, restart ? next : path.caller, path.pc});
            }
        }
        if (failures && !failures->empty()) return failures->front().pc;
        return {};
    }

public:
    mutable std::atomic<std::uint64_t> instructions{}, calls{}, probes{};
#ifdef SARIA_GAME_RECOMP
    // The offset table must outlive the executable mapping.
    std::shared_ptr<Module> randomized;
    GameServices services;
    Word linked_transfers{};
    std::vector<Word> game_offsets;
    std::unique_ptr<saria::phone::Executable> game;
#endif
    Module() = default;
    Module(const Module&) = delete;
    std::size_t CodeBytes() const { return bytes; }
    ~Module() { if (mapping != MAP_FAILED) munmap(mapping, bytes); }

    static std::shared_ptr<Module> Prepare(Word base, std::span<const std::uint8_t> text,
                                           bool frame_lights = false, std::span<const Word> candidates = {}) {
        if (!ValidText(base, text)) return {};
        std::vector<std::uint8_t> returns, callbacks;
        auto image = Compile(base, text, frame_lights);
        if (CheckText(base, text, base, frame_lights, &returns, nullptr, candidates, &callbacks, image.entries)) {
            // Test images may contain only fragments of executable code.
            std::fill(returns.begin(), returns.end(), 0);
            std::fill(callbacks.begin(), callbacks.end(), 0);
        }
        return Install(base, text, std::move(image), frame_lights, std::move(returns), std::move(callbacks));
    }

    static std::optional<Word> CheckText(Word base, std::span<const std::uint8_t> text,
                                         Word entry, bool frame_lights = false,
                                         std::vector<std::uint8_t>* returns = nullptr,
                                         std::vector<CoverageFailure>* failures = nullptr,
                                         std::span<const Word> candidates = {},
                                         std::vector<std::uint8_t>* callbacks = nullptr,
                                         std::span<const Word> native_entries = {}) {
        if (failures) failures->clear();
        if (!ValidText(base, text) || (!native_entries.empty() && native_entries.size() != text.size()/4)) {
            if (failures) failures->push_back({entry, entry, "The executable text range is invalid."});
            return entry;
        }
        auto read = [&](std::size_t i) { return TextWord(text, i); };
        auto sites = BuildCallbackSites(base, text.size()/4, frame_lights, read, candidates, native_entries);
        const auto failure = CheckPaths(base, entry, text.size()/4, frame_lights, read, native_entries,
                                        returns, failures, false, {}, sites);
        if (callbacks) *callbacks = std::move(sites);
        return failure;
    }

    // Inspection only. Neither pass below produces native entries or return permissions.
    static std::vector<CoverageFailure> InspectPastFailures(Word base, std::span<const std::uint8_t> text,
                                                            bool frame_lights) {
        std::vector<CoverageFailure> failures;
        if (ValidText(base, text))
            CheckPaths(base, base, text.size() / 4, frame_lights,
                       [&](std::size_t i) { return TextWord(text, i); }, {}, nullptr, &failures, true);
        return failures;
    }

    static std::vector<CoverageFailure> InspectCandidateEntries(Word base, std::span<const std::uint8_t> text,
                                                                bool lights, std::span<const Word> entries) {
        std::vector<CoverageFailure> failures;
        if (!entries.empty() && ValidText(base, text))
            CheckPaths(base, base, text.size() / 4, lights, [&](std::size_t i) { return TextWord(text, i); },
                       {}, nullptr, &failures, true, entries);
        return failures;
    }

    template<class Report>
    static bool SurveyText(Word base, std::span<const std::uint8_t> text, bool frame_lights,
                           Report report) {
        if (!ValidText(base, text)) return false;
        const std::size_t size = text.size() / 4;
        auto read = [&](std::size_t i) { return TextWord(text, i); };
        for (std::size_t i = 0; i < size; ++i) {
            const Word pc = base + static_cast<Word>(4 * i), word = read(i);
            // All words are inspected, including literal data. An isolated instruction
            // has no verified caller. Its preceding straight-line setup is only a candidate.
            const Path isolated{pc, pc, false, false, MaxDispatchSetup, pc, pc, pc};
            const auto edge = [&](Word target, bool, bool, bool = false, bool = false) {
                if (target < base || (target & 3) || (target - base) / 4 >= size)
                    report(pc, word, "The outgoing target is outside aligned ARM text.", std::optional{target});
            };
            if (const char* reason = InspectWord(base, size, frame_lights, read, isolated, edge,
                                                  [](std::size_t) {}))
                report(pc, word, reason, std::optional<Word>{});
            else if (IsRegisterBranch(word) || IsCreateThread(word) || IsIndexedBranch(word))
                report(pc, word, "The local target setup needs an incoming path proof.", std::optional<Word>{});
        }
        return true;
    }

    std::optional<Word> FirstMissingTarget(Word entry) const {
        return CheckPaths(base, entry, entries.size(), frame_lights,
            [&](std::size_t i) { return original[i]; }, entries, nullptr, nullptr, false, {}, callback_sites);
    }

#ifdef SARIA_COVERAGE_JIT
    struct CoverageProbe {
        bool guest_step{};
        const char* gap{};
        std::optional<Word> target;
        bool stop{};
        bool returning{};
    };

    // Only ordinary transfers have a failure path that precedes every guest
    // memory side effect. Control-flow loads can fail after inspecting a target.
    bool CanDelegateDataTransfer(Word pc, Word word) const {
        if (pc < base || (pc & 3) || (pc - base) / 4 >= entries.size()) return false;
        const auto i = (pc - base) / 4;
        if (original[i] != word || (entries[i] & LengthMask) != 1 ||
            FrameLightSite(frame_lights, pc, word) || IsStackLinkRestore(word)) return false;
        if (auto block = DecodeBlockTransfer(word)) return !block->ReturnsFromStack();
        return DecodeTransfer(word) || DecodeVfpMemoryTransfer(word) || DecodeVfpStack(word);
    }

    struct ReturnEdge {
        Word pc, op, target;
        bool operator==(const ReturnEdge&) const = default;
    };
    static constexpr std::array<ReturnEdge, 3> FoldReturns{{
        {0x004838d4, 0xe12fff1e, 0x0035084c},
        {0x00423218, 0xe12fff1e, 0x0035084c},
        {0x0047e2b0, 0xe8bd8010, 0x00377d64},
    }};

    bool HasEntry(Word address) const {
        return address >= base && !(address & 3) && (address - base) / 4 < entries.size() &&
               entries[(address - base) / 4];
    }

    // Validate the exact source and live destination before entering the emitted
    // return. The dispatcher separately checks execute permission and ARM mode.
    template<class Read>
    bool CanRunReturn(Word pc, Word op, Word target, Read read) const {
        if (!HasEntry(pc) || !HasEntry(target) || original[(pc - base) / 4] != op) return false;
        const auto index = (target - base) / 4;
        if (!return_sites[index] &&
            std::find(FoldReturns.begin(), FoldReturns.end(), ReturnEdge{pc, op, target}) == FoldReturns.end())
            return false;
        return read(target) == original[index];
    }

    // Classify dynamic calls and returns against the strict image.
    template<class ReadStack>
    CoverageProbe Probe(Word pc, Word word, Word cpsr, std::span<const Word,16> regs,
                        ReadStack read_stack) const {
        const auto inside = [&](Word addr) {
            return !(addr & 3) && addr >= base && (addr-base)/4 < entries.size();
        };
        if (!inside(pc)) return {true, "outside prepared image", {}};
        const auto i = (pc-base)/4;
        if (original[i] != word) return {true, "guest instruction changed", {}, true};
        if (!entries[i]) return {true, "missing native instruction", {}};
        if (FrameLightSite(frame_lights, pc, word)) return {};
        const auto read = [&](std::size_t j) { return original[j]; };
        const bool thread = IsCreateThread(word);
        const bool reg_branch = IsRegisterBranch(word);
        const bool computed = IsComputedAddBranch(word);
        const bool link = IsLinkReturn(word);
        const auto block = DecodeBlockTransfer(word);
        const bool pop = block && block->ReturnsFromStack();
        const auto restore = IsStackLinkRestore(word)
            ? SavedLinkEpilogue(base, entries.size(), i, read) : std::nullopt;
        if (!thread && !reg_branch && !computed && !link && !pop &&
            !(restore && restore->immediate_return)) {
            // SVC may reschedule or change registers through the kernel. All
            // exclusive operations use one backend's per-core reservation state.
            if ((word & 0x0f000000) == 0x0f000000 || DecodeExclusiveWord(word))
                return {true, nullptr, {}};
            return {};
        }
        const bool n = cpsr >> 31, z = (cpsr >> 30) & 1;
        const bool c = (cpsr >> 29) & 1, v = (cpsr >> 28) & 1;
        const bool tests[] = {z,c,n,v,c && !z,n == v,!z && n == v,true};
        const Word cond = word >> 28;
        if (cond < 14 && (tests[cond/2] == bool(cond & 1)))
            return {true, nullptr, {}};
        std::optional<Word> target;
        if (pop || restore) {
            const auto list = pop ? block->registers : restore->transfer.registers;
            target = read_stack(regs[13] + 4 * (std::popcount(list)-1));
        } else if (link) target = regs[14];
        else if (computed) target = regs[(word>>16)&15] + regs[word&15];
        else target = regs[thread ? 1 : word & 15];
        if (!target) return {true, "stack target unreadable", {}, true};
        if (link || pop || restore) {
            const bool admitted = inside(*target) && return_sites[(*target-base)/4];
            return {true, admitted ? nullptr : "unprepared return", target, false, true};
        }
        if (const auto fixed = StaticDispatchTarget(base,entries.size(),pc,word,read,frame_lights))
            return {true, *target == fixed->address ? nullptr : "static target differs", target, *target != fixed->address};
        const Word flag = thread ? ThreadPermit : CallbackPermit;
        const bool admitted = inside(*target) && (callback_sites[(*target-base)/4] & flag);
        return {true, admitted ? nullptr : thread ? "unprepared thread" : "unprepared callback", target};
    }
#endif

    bool MatchesText(Word address, std::span<const std::uint8_t> segment) const {
        const auto length = original.size() * sizeof(Word);
        return base == address && segment.size() >= length &&
               std::memcmp(original.data(), segment.data(), length) == 0;
    }

    template<class Fetch>
    unsigned RunRegion(std::span<Word,16> regs, Word& cpsr, std::uint64_t budget,
                       Fetch fetch, [[maybe_unused]] std::uint64_t& executed) const {
        const Word pc = regs[15];
        if (!budget || (cpsr & 0x0100023fu) != 0x10 || pc < base || (pc & 3)) return 0;
        const auto i = (pc - base) / 4;
        if (i >= regions.size() || !regions[i]) return 0;
        const auto* entry = static_cast<const Word*>(mapping) + regions[i];
        const Word size = entry[-1] * 4;
        if ((pc & 4095) + size > 4096) return 0;
        const auto* live = fetch(pc, size);
        if (!live || std::memcmp(live, original.data() + i, size)) return 0;
#ifdef __aarch64__
        using Function = std::uint64_t(*)(Word*, Word*, Word);
        const auto fn = reinterpret_cast<Function>(const_cast<Word*>(entry));
        const auto result = fn(regs.data(), &cpsr, Word(std::min<std::uint64_t>(budget, 4096)));
        if (result) {
            executed += result >> 32;
            instructions.fetch_add(result >> 32, std::memory_order_relaxed);
            calls.fetch_add(1, std::memory_order_relaxed);
        }
        return Word(result);
#else
        return 0;
#endif
    }

    template<class Read>
    unsigned RunSlice(std::span<Word, 16> regs, Word& cpsr, std::uint64_t budget,
                      unsigned limit, Read read, [[maybe_unused]] NativeMemory* memory = nullptr,
                      [[maybe_unused]] std::uint64_t* executed = nullptr,
                      [[maybe_unused]] bool verified_return = false) const {
        const Word pc = regs[15];
        if (!budget || !limit || (cpsr & 0x0100023fu) != 0x10 || pc < base || (pc & 3)) return 0;
        const std::size_t i = (pc - base) / 4;
        if (i >= entries.size()) return 0;
        probes.fetch_add(1, std::memory_order_relaxed);
        const Word entry = entries[i];
        const Word available = std::min<Word>(entry & LengthMask, limit);
        Word count = 0;
        unsigned ticks = 0;
        while (count < available) {
            const Word word = original[i + count];
            if (read(pc + 4 * count) != word) break;
            const auto step_cost = cycles[i + count];
            // As on the other CPU backends, a single instruction may span a timer boundary.
            if (count && ticks + step_cost > budget) break;
            ticks += static_cast<unsigned>(step_cost);
            ++count;
        }
        if (!count) return 0;
#if defined(__aarch64__)
        using Function = Word(*)(Word*, Word*, Word, NativeMemory*, const std::uint8_t*, const std::uint8_t*);
        regs[15] = pc + 4 * count;
        const auto native = reinterpret_cast<Function>(static_cast<Word*>(mapping) + (entry >> 4));
        const auto* returns = return_sites.data();
#ifdef SARIA_COVERAGE_JIT
        if (verified_return) returns = coverage_returns.data();
#endif
        if (!native(regs.data(), &cpsr, count, memory, returns, callback_sites.data())) {
            regs[15] = pc;
            return 0;
        }
        if (executed) *executed += count;
        instructions.fetch_add(count, std::memory_order_relaxed);
        calls.fetch_add(1, std::memory_order_relaxed);
        return ticks;
#else
        return 0;
#endif
    }

};
inline std::shared_ptr<Module> active;
} // namespace OOT3D::NativePrototype
