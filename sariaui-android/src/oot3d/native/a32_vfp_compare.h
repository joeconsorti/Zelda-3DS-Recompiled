// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "oot3d/native/a32_transfer.h"

namespace OOT3D::NativePrototype {
struct VfpCompare {
    Word left, right; // Register indices in the selected S or D bank.
    bool wide, zero, signal_all_nans;
};

inline std::optional<VfpCompare> DecodeVfpCompare(Word word) {
    if ((word >> 28) == 15 || (word & 0x0fbe0e50) != 0x0eb40a40) return {};
    const bool wide = word & (1u << 8), zero = word & (1u << 16);
    const Word d = (word >> 22) & 1, m = (word >> 5) & 1;
    const Word vd = (word >> 12) & 15, vm = word & 15;
    if ((wide && (d || m)) || (zero && (vm || m))) return {};
    return VfpCompare{wide ? vd : vd * 2 + d, wide ? vm : vm * 2 + m,
                      wide, zero, bool(word & 0x80)};
}

inline void EmitVfpCompare(const VfpCompare& op, std::vector<Word>& code) {
    const auto require = [&](Word cbz) {
        const auto i = code.size();
        code.push_back(cbz);
        return i;
    };
    const auto context = require(0xb4000003); // cbz x3,failure
    constexpr auto lanes = offsetof(NativeMemory, vfp_registers) / sizeof(void*);
    constexpr auto status = offsetof(NativeMemory, fpscr) / sizeof(void*);
    code.push_back(0xf9400069 | (Word(lanes) << 10)); // ldr x9,[x3,#lanes]
    code.push_back(0xf940006a | (Word(status) << 10)); // ldr x10,[x3,#status]
    const auto registers = require(0xb4000009);
    const auto fpscr = require(0xb400000a);
    code.push_back(0xb940014b); // ldr w11,[x10]
    const Word load = op.wide ? 0xfd400120 : 0xbd400120; // ldr d0/s0,[x9,#offset]
    code.push_back(load | (op.left << 10));
    if (!op.zero) code.push_back(load | (op.right << 10) | 1);

    // Only FZ and DN affect comparison. Collect fresh exceptions without
    // enabling host traps, and restore the caller's entire FP environment.
    code.push_back(0xd53b440c); // mrs x12,FPCR
    code.push_back(0xd53b442d); // mrs x13,FPSR
    code.push_back(0x1208056e); // and w14,w11,#0x03000000
    code.push_back(0xd51b440e); // msr FPCR,x14
    code.push_back(0xd51b443f); // msr FPSR,xzr
    const Word compare = op.zero ? 0x1e202008 : 0x1e212000; // fcmp s0,#0 or s0,s1
    code.push_back(compare | (Word(op.wide) << 22) | (Word(op.signal_all_nans) << 4));
    code.push_back(0xd53b420e); // mrs x14,NZCV
    code.push_back(0xd53b442f); // mrs x15,FPSR
    code.push_back(0xd51b440c); // msr FPCR,x12
    code.push_back(0xd51b442d); // msr FPSR,x13
    code.push_back(0x0a4b21f0); // and w16,w15,w11,lsr #8 (guest enabled exceptions)
    const auto trap = require(0x35000010); // cbnz w16,failure
    code.push_back(0x2a0f016b); // orr w11,w11,w15 (sticky exceptions)
    code.push_back(0x33006d6e); // bfxil w14,w11,#0,#28
    code.push_back(0xb900014e); // str w14,[x10]
    code.push_back(0x52800020); // mov w0,#1
    code.push_back(0xd65f03c0); // ret
    for (auto site : {context, registers, fpscr, trap})
        code[site] |= Word(code.size() - site) << 5;
    code.push_back(0x52800000); // mov w0,#0
    code.push_back(0xd65f03c0);
}
} // namespace OOT3D::NativePrototype
