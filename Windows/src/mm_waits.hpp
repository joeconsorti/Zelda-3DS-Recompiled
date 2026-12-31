// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>

namespace desktop {
// Only substitute known 100 microsecond hints. Event waits, VBlank and
// arbitrary game delays retain their original scheduling semantics.
constexpr bool mmSdkYield(std::uint32_t returnPc, std::int64_t nanoseconds){
    if(nanoseconds!=100000)return false;
    switch(returnPc){
    case 0x197414: // two updates in the same frame, with no completion poll
    case 0x1f1c70: case 0x1f1c8c: case 0x1f1ca8:
    case 0x1f1cc4: case 0x1f1ce0: case 0x1f1dec: case 0x1f1e44:
    case 0x1407ac: case 0x5e1d90:
        return true;
    default:return false;
    }
}
}
