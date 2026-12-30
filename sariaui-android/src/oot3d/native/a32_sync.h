// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "oot3d/native/a32_transfer.h"

namespace OOT3D::NativePrototype {
struct StatusRegisterAccess { Word reg; bool write; };
inline std::optional<StatusRegisterAccess> DecodeStatusRegister(Word word) {
    if ((word >> 28) == 15) return {};
    const Word rd = (word >> 12) & 15, rm = word & 15;
    if ((word & 0x0fff0fff) == 0x010f0000 && rd != 15) return StatusRegisterAccess{rd, false};
    if ((word & 0x0ffffff0) == 0x0128f000 && rm != 15) return StatusRegisterAccess{rm, true};
    return {};
}

inline void EmitStatusRegister(StatusRegisterAccess op, std::vector<Word>& code) {
    code.push_back(0xb9400025); // ldr w5,[x1] (CPSR)
    if (op.write) {
        code.push_back(0xb9400004 | (op.reg << 10)); // MSR CPSR_f,Rm: update NZCVQ
        code.push_back(0x330068a4); // bfxil w4,w5,#0,#27; preserve GE and control bits
        code.push_back(0xb9000024);
    } else {
        code.push_back(0xb9000005 | (op.reg << 10));
    }
}

inline std::optional<Word> DecodeThreadTls(Word word) {
    const Word rd = (word >> 12) & 15;
    if ((word >> 28) == 15 || rd == 15 || (word & 0x0fff0fff) != 0x0e1d0f70) return {};
    return rd; // MRC p15,0,Rt,c13,c0,3 (TPIDRURO)
}

inline void EmitThreadTls(Word rd, std::vector<Word>& code) {
    code.push_back(0xb5000063); // cbnz x3,read
    code.push_back(0x52800000); // mov w0,#0
    code.push_back(0xd65f03c0);
    code.push_back(0xb9400064 | (Word(offsetof(NativeMemory, thread_tls) / 4) << 10));
    code.push_back(0xb9000004 | (rd << 10)); // str w4,[x0,#rd*4]
}

inline std::optional<Word> NativeArm11Barrier(Word word) {
    if ((word >> 28) == 15 || ((word >> 12) & 15) == 15) return {};
    switch (word & 0x0fff0fff) {
    case 0x0e070fba: return 0xd5033fbf; // MCR p15,0,Rt,c7,c10,5 -> DMB SY
    case 0x0e070f9a: return 0xd5033f9f; // MCR p15,0,Rt,c7,c10,4 -> DSB SY
    case 0x0e070f95: return 0xd5033fdf; // MCR p15,0,Rt,c7,c5,4 -> ISB
    default: return {};
    }
}

enum class ExclusiveKind : Word { Store, Load, Clear, StoreHalf, LoadHalf };
struct ExclusiveWordOp {
    ExclusiveKind kind;
    Word base, result, source;
};

inline std::optional<ExclusiveWordOp> DecodeExclusiveWord(Word word) {
    if (word == 0xf57ff01f) return ExclusiveWordOp{ExclusiveKind::Clear, 0, 0, 0};
    const Word rn = (word >> 16) & 15, rd = (word >> 12) & 15, rm = word & 15;
    if ((word >> 28) == 15 || rn == 15 || rd == 15) return {};
    const bool half = (word & 0x00600000) == 0x00600000;
    const Word form = half ? (word ^ 0x00600000) : word;
    if ((form & 0x0ff00fff) == 0x01900f9f)
        return ExclusiveWordOp{half ? ExclusiveKind::LoadHalf : ExclusiveKind::Load, rn, rd, 0};
    if ((form & 0x0ff00ff0) == 0x01800f90 && rm != 15 && rd != rn && rd != rm)
        return ExclusiveWordOp{half ? ExclusiveKind::StoreHalf : ExclusiveKind::Store, rn, rd, rm};
    return {};
}

inline void EmitExclusiveWord(const ExclusiveWordOp& op, std::vector<Word>& code) {
    const auto no_bus = code.size();
    code.push_back(0); // cbz x3,failed
    constexpr auto slot = offsetof(NativeMemory, exclusive) / sizeof(void*);
    code.push_back(0xf9400070 | ((slot + static_cast<Word>(op.kind)) << 10));
    const auto no_access = code.size();
    code.push_back(0); // cbz x16,failed
    if (op.kind != ExclusiveKind::Clear) {
        code.push_back(0xb9400001 | (op.base << 10)); // w1 = address
        code.push_back(0x91000002 | ((4 * op.result) << 10)); // x2 = result register
    } else {
        code.push_back(0x2a1f03e1); // mov w1,wzr
        code.push_back(0xaa1f03e2); // mov x2,xzr
    }
    const bool store = op.kind == ExclusiveKind::Store || op.kind == ExclusiveKind::StoreHalf;
    if (store)
        code.push_back(0xb9400004 | (op.source << 10)); // w4 = value
    code.push_back(0xf9400060); // ldr x0,[x3] (bus context)
    code.push_back(store ? 0x2a0403e3 : 0x2a1f03e3); // mov w3,w4/wzr
    code.push_back(0xd61f0200); // br x16
    code[no_bus] = 0xb4000003 | (Word(code.size() - no_bus) << 5);
    code[no_access] = 0xb4000010 | (Word(code.size() - no_access) << 5);
    code.push_back(0x52800000); // failed: mov w0,#0
    code.push_back(0xd65f03c0);
}
} // namespace OOT3D::NativePrototype
