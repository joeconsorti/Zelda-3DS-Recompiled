// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "oot3d/native/a32_transfer.h"

namespace OOT3D::NativePrototype {
enum class VfpMath {
    Move, Abs, Neg, Sqrt, Add, Sub, Mul, Div, Mla, Mls, Nmla, Nmls, Nmul,
    FromSigned, FromUnsigned, ToSigned, ToUnsigned, ChangeSize
};

struct VfpArithmetic {
    VfpMath kind;
    Word dst, left, right; // register numbers in the specified S or D bank
    bool dst_double, src_double;
};

inline std::optional<VfpArithmetic> DecodeVfpArithmetic(Word word) {
    if ((word >> 28) == 15) return {};
    VfpMath kind;
    bool binary = true;
    switch (word & 0x0fb00e50) {
    case 0x0e000a00: kind = VfpMath::Mla; break;
    case 0x0e000a40: kind = VfpMath::Mls; break;
    case 0x0e100a00: kind = VfpMath::Nmls; break;
    case 0x0e100a40: kind = VfpMath::Nmla; break;
    case 0x0e200a00: kind = VfpMath::Mul; break;
    case 0x0e200a40: kind = VfpMath::Nmul; break;
    case 0x0e300a00: kind = VfpMath::Add; break;
    case 0x0e300a40: kind = VfpMath::Sub; break;
    case 0x0e800a00: kind = VfpMath::Div; break;
    default:
        binary = false;
        switch (word & 0x0fbf0ed0) {
        case 0x0eb00a40: kind = VfpMath::Move; break;
        case 0x0eb00ac0: kind = VfpMath::Abs; break;
        case 0x0eb10a40: kind = VfpMath::Neg; break;
        case 0x0eb10ac0: kind = VfpMath::Sqrt; break;
        case 0x0eb70ac0: kind = VfpMath::ChangeSize; break;
        case 0x0eb80a40: kind = VfpMath::FromUnsigned; break;
        case 0x0eb80ac0: kind = VfpMath::FromSigned; break;
        case 0x0ebc0ac0: kind = VfpMath::ToUnsigned; break;
        case 0x0ebd0ac0: kind = VfpMath::ToSigned; break;
        default: return {};
        }
    }
    const bool wide = word & 0x100;
    const bool dst_double = kind == VfpMath::ChangeSize ? !wide :
                            wide && kind != VfpMath::ToSigned && kind != VfpMath::ToUnsigned;
    const bool src_double = wide && kind != VfpMath::FromSigned && kind != VfpMath::FromUnsigned;
    const Word d = (word >> 22) & 1, n = (word >> 7) & 1, m = (word >> 5) & 1;
    if ((dst_double && d) || (src_double && (m || (binary && n)))) return {}; // D0-D15 on ARM11
    const Word vd = (word >> 12) & 15, vn = (word >> 16) & 15, vm = word & 15;
    return VfpArithmetic{kind, dst_double ? vd : vd * 2 + d, src_double ? vn : vn * 2 + n,
                         src_double ? vm : vm * 2 + m, dst_double, src_double};
}

inline void EmitVfpArithmetic(const VfpArithmetic& op, std::vector<Word>& code) {
    std::array<std::size_t, 5> guards{};
    unsigned guard_count = 0;
    const auto guard = [&](Word branch) {
        guards[guard_count++] = code.size();
        code.push_back(branch);
    };
    guard(0xb4000003); // cbz x3,failed
    code.push_back(0xf9400069 | (Word(offsetof(NativeMemory, vfp_registers) / sizeof(void*)) << 10));
    code.push_back(0xf940006a | (Word(offsetof(NativeMemory, fpscr) / sizeof(void*)) << 10));
    guard(0xb4000009); // cbz x9,failed
    guard(0xb400000a); // cbz x10,failed
    code.push_back(0xb940014b); // ldr w11,[x10] (guest FPSCR)
    code.push_back(0x7210097f); // tst w11,#0x70000 (short-vector length)
    guard(0x54000001); // b.ne failed; these entries implement scalar VFP
    const Word load = op.src_double ? 0xfd400120 : 0xbd400120;
    const Word store = op.dst_double ? 0xfd000120 : 0xbd000120;
    const Word width = Word(op.src_double) << 22;
    code.push_back(load | (op.right << 10) | 1); // s1/d1 = Vm
    const bool raw = op.kind == VfpMath::Move || op.kind == VfpMath::Abs || op.kind == VfpMath::Neg;
    if (raw) {
        // Bitwise VFP operations preserve NaN payloads and never touch exception status.
        if (op.kind == VfpMath::Move) code.push_back(0x1e204020 | width); // fmov s0,s1
        if (op.kind == VfpMath::Abs) code.push_back(0x1e20c020 | width); // fabs s0,s1
        if (op.kind == VfpMath::Neg) code.push_back(0x1e214020 | width); // fneg s0,s1
    } else {
        code.push_back(0xd53b440c); // mrs x12,FPCR
        code.push_back(0xd53b442d); // mrs x13,FPSR
        code.push_back(0x120a0d6e); // and w14,w11,#0x03c00000 (DN,FZ,RMode)
        code.push_back(0xd51b440e); // msr FPCR,x14
        code.push_back(0xd51b443f); // msr FPSR,xzr
        switch (op.kind) {
        case VfpMath::Sqrt: code.push_back(0x1e21c020 | width); break;
        case VfpMath::ChangeSize:
            code.push_back(op.dst_double ? 0x1e22c020 : 0x1e624020); // fcvt d0,s1 / s0,d1
            break;
        case VfpMath::FromSigned:
        case VfpMath::FromUnsigned:
            code.push_back(0x1e260024); // fmov w4,s1
            code.push_back(0x1e220080 | (Word(op.dst_double) << 22) |
                           (Word(op.kind == VfpMath::FromUnsigned) << 16)); // [su]cvtf s0/d0,w4
            break;
        case VfpMath::ToSigned:
        case VfpMath::ToUnsigned:
            code.push_back(0x1e380024 | width | (Word(op.kind == VfpMath::ToUnsigned) << 16)); // fcvtz[su] w4,s1/d1
            code.push_back(0x1e270080); // fmov s0,w4 (the integer uses an S lane)
            break;
        default:
            code.push_back(load | (op.left << 10)); // s0/d0 = Vn; both inputs captured before Vd is written
            switch (op.kind) {
            case VfpMath::Add: code.push_back(0x1e212800 | width); break;
            case VfpMath::Sub: code.push_back(0x1e213800 | width); break;
            case VfpMath::Div: code.push_back(0x1e211800 | width); break;
            default:
                code.push_back(0x1e210800 | width); // fmul s0,s0,s1, separately rounded on VFPv2
                if (op.kind == VfpMath::Nmul || op.kind == VfpMath::Mls || op.kind == VfpMath::Nmla)
                    code.push_back(0x1e214000 | width); // fneg s0,s0
                if (op.kind != VfpMath::Mul && op.kind != VfpMath::Nmul) {
                    code.push_back(load | (op.dst << 10) | 1); // s1 = original accumulator
                    if (op.kind == VfpMath::Nmla || op.kind == VfpMath::Nmls)
                        code.push_back(0x1e214021 | width); // fneg s1,s1
                    code.push_back(0x1e202820 | width); // fadd s0,s1,s0 (accumulator is first NaN operand)
                }
            }
        }
        code.push_back(0xd53b442f); // mrs x15,FPSR
        code.push_back(0xd51b440c); // msr FPCR,x12
        code.push_back(0xd51b442d); // msr FPSR,x13
        code.push_back(0x0a4b21f0); // and w16,w15,w11,lsr #8
        guard(0x35000010); // enabled guest trap: leave destination and guest status untouched
        code.push_back(0x2a0f016b); // accumulate guest exceptions
        code.push_back(0xb900014b); // str w11,[x10]
    }
    code.push_back(store | (op.dst << 10));
    code.push_back(0x52800020); // mov w0,#1
    code.push_back(0xd65f03c0);
    for (unsigned i = 0; i < guard_count; ++i) code[guards[i]] |= Word(code.size() - guards[i]) << 5;
    code.push_back(0x52800000);
    code.push_back(0xd65f03c0);
}
} // namespace OOT3D::NativePrototype
