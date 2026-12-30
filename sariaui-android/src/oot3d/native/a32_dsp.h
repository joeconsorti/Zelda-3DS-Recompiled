// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "oot3d/native/a32_transfer.h"

namespace OOT3D::NativePrototype {
enum class DspKind {
    UnsignedSaturate, HalfwordMultiplyAdd, HalfwordMultiply, UnsignedSubtractBytes,
    PackHalfwordBottomTop, PackHalfwordTopBottom
};

struct DspOperation {
    DspKind kind;
    Word dst, left, right, addend, shift;
    bool high_left, high_right;
};

inline std::optional<DspOperation> DecodeDsp(Word word) {
    if ((word >> 28) == 15) return {};
    const Word rn = (word >> 16) & 15, rd = (word >> 12) & 15, rm = word & 15;
    if (rd == 15 || rm == 15) return {};
    if ((word & 0x0fe00030) == 0x06e00010)
        return DspOperation{DspKind::UnsignedSaturate, rd, rm, (word >> 16) & 31,
                            0, (word >> 7) & 31, bool(word & 64), false};
    if (rn == 15) return {};
    if ((word & 0x0ff00030) == 0x06800010) {
        const Word shift = (word >> 7) & 31;
        // Store the low-half source first and the high-half source second.
        if (word & 64)
            return DspOperation{DspKind::PackHalfwordTopBottom, rd, rm, rn, 0, shift, false, false};
        return DspOperation{DspKind::PackHalfwordBottomTop, rd, rn, rm, 0, shift, false, false};
    }
    if ((word & 0x0ff00ff0) == 0x06600ff0)
        return DspOperation{DspKind::UnsignedSubtractBytes, rd, rn, rm, 0, 0, false, false};
    const Word rs = (word >> 8) & 15;
    if (rs != 15 && (word & 0x0ff00090) == 0x01000080)
        return DspOperation{DspKind::HalfwordMultiplyAdd, rn, rm, rs, rd, 0, bool(word & 32), bool(word & 64)};
    if (rs != 15 && (word & 0x0ff0f090) == 0x01600080)
        return DspOperation{DspKind::HalfwordMultiply, rn, rm, rs, 0, 0, bool(word & 32), bool(word & 64)};
    return {};
}

inline void EmitDsp(const DspOperation& op, std::vector<Word>& code) {
    code.push_back(0xb9400003 | (op.left << 10));
    switch (op.kind) {
    case DspKind::PackHalfwordBottomTop:
    case DspKind::PackHalfwordTopBottom:
        code.push_back(0xb9400006 | (op.right << 10));
        if (op.kind == DspKind::PackHalfwordTopBottom) {
            // ASR #32 (encoded zero) fills the low half with the sign bit.
            const Word shift = op.shift ? op.shift : 31;
            code.push_back(0x13007c63 | (shift << 16)); // asr w3,w3,#shift
        } else if (op.shift) {
            code.push_back(0x530000c6 | ((32 - op.shift) << 16) | ((31 - op.shift) << 10));
        }
        code.push_back(0x33003c66); // bfxil w6,w3,#0,#16
        break;
    case DspKind::UnsignedSaturate: {
        if (op.high_left) { // ASR #0 encodes ASR #32.
            const Word bits = op.shift ? op.shift : 31;
            code.push_back(0x13007c63 | (bits << 16));
        } else if (op.shift) {
            code.push_back(0x53000063 | ((32 - op.shift) << 16) | ((31 - op.shift) << 10));
        }
        LoadConstant(code, 4, (1u << op.right) - 1);
        code.push_back(0x7100007f); // cmp w3,#0
        code.push_back(0x1a9fa066); // csel w6,w3,wzr,ge
        code.push_back(0x6b0400df); // cmp w6,w4
        code.push_back(0x1a8490c6); // csel w6,w6,w4,ls
        code.push_back(0x6b0300df); // cmp w6,w3
        code.push_back(0x1a9f07e7); // cset w7,ne
        break;
    }
    case DspKind::HalfwordMultiply:
    case DspKind::HalfwordMultiplyAdd:
        code.push_back(0xb9400004 | (op.right << 10));
        code.push_back(op.high_left ? 0x13107c63 : 0x13003c63);  // ASR #16 or SXTH
        code.push_back(op.high_right ? 0x13107c84 : 0x13003c84);
        if (op.kind == DspKind::HalfwordMultiply) {
            code.push_back(0x1b047c66); // mul w6,w3,w4; leaves APSR.Q unchanged
            break;
        }
        code.push_back(0xb9400005 | (op.addend << 10));
        code.push_back(0x1b047c63); // mul w3,w3,w4
        code.push_back(0x2b050066); // adds w6,w3,w5
        code.push_back(0x1a9f77e7); // cset w7,vs
        break;
    case DspKind::UnsignedSubtractBytes:
        code.push_back(0xb9400004 | (op.right << 10));
        code.push_back(0x1e270060); // fmov s0,w3
        code.push_back(0x1e270081); // fmov s1,w4
        code.push_back(0xd53b4426); // preserve host FPSR.QC
        code.push_back(0x2e212c00); // uqsub v0.8b,v0.8b,v1.8b
        code.push_back(0xd51b4426);
        code.push_back(0x1e260006); // fmov w6,s0
        break;
    }
    if (op.kind == DspKind::HalfwordMultiplyAdd || op.kind == DspKind::UnsignedSaturate) {
        code.push_back(0xb9400025); // ldr w5,[x1]
        code.push_back(0x2a076ca5); // OR in the sticky Q bit; preserve NZCV and GE
        code.push_back(0xb9000025);
    }
    code.push_back(0xb9000006 | (op.dst << 10));
}
} // namespace OOT3D::NativePrototype
