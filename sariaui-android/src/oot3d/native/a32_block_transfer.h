// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <bit>
#include "oot3d/native/a32_transfer.h"

namespace OOT3D::NativePrototype {
struct BlockTransfer {
    Word base, registers;
    bool pre, up, write_back, load;
    Word post_bytes{}; // Nonzero when a single post-indexed LDR skips a larger stack frame.
    bool ReturnsFromStack() const { return (registers & 0x8000) != 0; }
};

inline std::optional<BlockTransfer> DecodeBlockTransfer(Word word) {
    if ((word >> 28) == 15) return {};
    // POP {pc} also has a single-register post-indexed LDR encoding.
    if ((word & 0x0ffff003u) == 0x049df000u && (word & 4095))
        return BlockTransfer{13, 0x8000, false, true, true, true, word & 4095};
    if ((word & 0x0e400000) != 0x08000000) return {};
    const Word rn = (word >> 16) & 15, list = word & 0xffff;
    const bool write_back = word & (1u << 21);
    // Only the stack-return form may load PC. Exclude SP and LR in that list.
    if ((list & 0x8000) && ((word & 0x0fff0000) != 0x08bd0000 || (list & 0x6000))) return {};
    if (!list || rn == 15 || (write_back && (list & (1u << rn)))) return {};
    return BlockTransfer{rn, list, bool(word & (1u << 24)), bool(word & (1u << 23)),
                         write_back, bool(word & (1u << 20))};
}

inline void EmitBlockTransfer(const BlockTransfer& op, Word text_base, Word word_count, std::vector<Word>& code,
                              bool check_saved_lr = false) {
    const auto missing_bus = code.size();
    code.push_back(0); // cbz x3,failed
    constexpr auto slot = offsetof(NativeMemory, block_access) / sizeof(void*);
    code.push_back(0xf9400070 | ((slot + Word(op.load)) << 10)); // x16 = host bulk read/write
    const auto missing_callback = code.size();
    code.push_back(0); // cbz x16,failed
    // 64 bytes of transfer data followed by saved x19, x30 and x20.
    code.push_back(0xd10183ff); // sub sp,sp,#96
    code.push_back(0xa9047bf3); // stp x19,x30,[sp,#64]
    code.push_back(0xf9002bf4); // str x20,[sp,#80]
    const bool check_return = op.ReturnsFromStack() || check_saved_lr;
    if (check_return) code.push_back(0xf9002fe4); // str x4,[sp,#88] (return map)
    code.push_back(0xaa0003f3); // mov x19,x0
    code.push_back(0xb9400265 | (op.base << 10)); // ldr w5,[x19,#rn*4]
    const Word count = std::popcount(op.registers);
    const Word bytes = op.post_bytes ? op.post_bytes : count * 4;
    code.push_back((op.up ? 0x110000b4 : 0x510000b4) | (bytes << 10)); // w20 = updated base
    if (op.up)
        code.push_back(0x110000a1 | ((op.pre ? 4u : 0u) << 10)); // first = base + (IB ? 4 : 0)
    else
        code.push_back(0x11000281 | ((op.pre ? 0u : 4u) << 10)); // first = updated + (DA ? 4 : 0)
    auto copy_registers = [&](bool to_guest) {
        Word position = 0;
        for (Word reg = 0; reg < 16; ++reg) {
            if (!(op.registers & (1u << reg))) continue;
            if (to_guest) {
                code.push_back(0xb94003e4 | (position << 10)); // ldr w4,[sp,#slot*4]
                code.push_back(0xb9000264 | (reg << 10)); // str w4,[x19,#reg*4]
            } else {
                code.push_back(0xb9400264 | (reg << 10));
                code.push_back(0xb90003e4 | (position << 10));
            }
            ++position;
        }
    };
    if (!op.load) copy_registers(false);
    code.push_back(0x910003e2); // mov x2,sp
    code.push_back(0xf9400060); // ldr x0,[x3] (context)
    code.push_back(0x52800003 | (count << 5)); // w3 = count
    code.push_back(0xd63f0200); // blr x16
    const auto fault = code.size();
    code.push_back(0); // cbz w0,restore
    std::array<std::size_t, 3> invalid{};
    if (check_return) {
        // Inspect the buffered PC or saved LR before committing any register or SP.
        // Each set byte identifies a reachable, ahead-of-time-checked call continuation.
        code.push_back(0x52800000); // mov w0,#0
        code.push_back(0xb94003e5 | ((count - 1) << 10)); // ldr w5,[sp,#saved_pc]
        LoadConstant(code, 6, text_base);
        code.push_back(0x4b0600a5); // sub w5,w5,w6
        code.push_back(0x720004bf); // tst w5,#3
        invalid[0] = code.size();
        code.push_back(0x54000001); // b.ne restore
        code.push_back(0x53027ca5); // lsr w5,w5,#2
        LoadConstant(code, 6, word_count);
        code.push_back(0x6b0600bf); // cmp w5,w6
        invalid[1] = code.size();
        code.push_back(0x54000002); // b.hs restore
        code.push_back(0xf9402fe7); // ldr x7,[sp,#88]
        code.push_back(0x386548e7); // ldrb w7,[x7,w5,uxtw]
        invalid[2] = code.size();
        code.push_back(0x34000007); // cbz w7,restore
        code.push_back(0x52800020); // mov w0,#1
    }
    if (op.load) copy_registers(true);
    if (op.write_back) code.push_back(0xb9000274 | (op.base << 10)); // str w20,[x19,#rn*4]
    if (check_return)
        for (const auto site : invalid) code[site] |= Word(code.size() - site) << 5;
    code[fault] = 0x34000000 | (static_cast<Word>(code.size() - fault) << 5);
    code.push_back(0xf9402bf4); // ldr x20,[sp,#80]
    code.push_back(0xa9447bf3); // ldp x19,x30,[sp,#64]
    code.push_back(0x910183ff); // add sp,sp,#96
    code.push_back(0xd65f03c0); // ret (w0 = callback result)
    code[missing_bus] = 0xb4000003 | (static_cast<Word>(code.size() - missing_bus) << 5);
    code[missing_callback] = 0xb4000010 | (static_cast<Word>(code.size() - missing_callback) << 5);
    code.push_back(0x52800000); // failed: mov w0,#0
    code.push_back(0xd65f03c0);
}
} // namespace OOT3D::NativePrototype
