// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "oot3d/native/a32_transfer.h"

namespace OOT3D::NativePrototype {
enum class Product { Low, UnsignedLong, SignedLong, DoubleAccumulate };

struct Multiply {
    Product kind;
    Word dst, addend, left, right;
    bool accumulate, set_flags;
};

inline std::optional<Multiply> DecodeMultiply(Word word) {
    if ((word >> 28) == 15 || (word & 0xf0) != 0x90) return {};
    const Word dst = (word >> 16) & 15, addend = (word >> 12) & 15;
    const Word left = word & 15, right = (word >> 8) & 15;
    if (dst == 15 || addend == 15 || left == 15 || right == 15) return {};
    const bool accumulate = word & (1u << 21), flags = word & (1u << 20);
    if ((word & 0x0fc00000) == 0) {
        if (!accumulate && addend != 0) return {};
        return Multiply{Product::Low, dst, addend, left, right, accumulate, flags};
    }
    if (dst == addend) return {}; // distinct high and low destinations
    if ((word & 0x0ff00000) == 0x00400000)
        return Multiply{Product::DoubleAccumulate, dst, addend, left, right, true, false};
    if ((word & 0x0f800000) != 0x00800000) return {};
    const auto kind = (word & (1u << 22)) ? Product::SignedLong : Product::UnsignedLong;
    return Multiply{kind, dst, addend, left, right, accumulate, flags};
}

inline void EmitMultiply(const Multiply& op, std::vector<Word>& code) {
    // For long products dst is RdHi and addend is RdLo. Read operands before
    // writing either result: ARMv6 permits the two sources to alias destinations.
    code.push_back(0xb9400003 | (op.left << 10)); // ldr w3,[x0,#left*4]
    code.push_back(0xb9400004 | (op.right << 10)); // ldr w4,[x0,#right*4]
    const bool wide = op.kind != Product::Low;
    if (op.accumulate) {
        code.push_back(0xb9400005 | (op.addend << 10));
        if (wide) {
            code.push_back(0xb9400006 | (op.dst << 10));
            // UMAAL adds the two unsigned register values separately. UMLAL
            // and SMLAL use their concatenation as the 64-bit accumulator.
            code.push_back(op.kind == Product::DoubleAccumulate ? 0x8b0600a5 : 0xaa0680a5);
        }
    }
    const Word add_reg = op.accumulate ? 5 : 31;
    Word multiply_add = 0x1b040063; // madd w3,w3,w4,wA
    if (wide) multiply_add = op.kind == Product::SignedLong ? 0x9b240063 : 0x9ba40063;
    code.push_back(multiply_add | (add_reg << 10)); // madd / smaddl / umaddl
    if (wide) {
        code.push_back(0xb9000003 | (op.addend << 10)); // low result
        code.push_back(0xd360fc66); // lsr x6,x3,#32
        code.push_back(0xb9000006 | (op.dst << 10)); // high result
    } else {
        code.push_back(0xb9000003 | (op.dst << 10));
    }
    if (op.set_flags) {
        code.push_back(wide ? 0xea03007f : 0x6a03007f); // tst x3,x3 / tst w3,w3
        code.push_back(0xd53b4206); // mrs x6,NZCV
        code.push_back(0xb9400025); // ldr w5,[x1]
        code.push_back(0x330074a6); // bfxil w6,w5,#0,#30 (retain guest C,V and control)
        code.push_back(0xb9000026); // str w6,[x1]
    }
}
} // namespace OOT3D::NativePrototype
