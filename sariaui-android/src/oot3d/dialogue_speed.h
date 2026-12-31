// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>

namespace OOT3D::DialogueSpeed {
inline std::atomic<int> mode{0};

// At the reveal call, s1 is the old clock and s0 is the updated one. Only
// the fractional remainder carries forward. Change the parser's actual
// character budget, leaving the clock, control codes and waits untouched.
inline std::uint32_t budget(int speed,std::uint32_t count,std::uint32_t before,
                            std::uint32_t after){
    if(speed==2)return 4096;
    if(speed!=1 || count>2048)return count;
    const float start=std::bit_cast<float>(before),end=std::bit_cast<float>(after);
    // Double the fractional ticks too. Half-character steps should become
    // one letter on every tick, instead of two letters every other tick.
    if(start>=0 && end>=start && end<=65536 && std::floor(end)-std::floor(start)==count)
        return std::uint32_t(2*end)-std::uint32_t(2*start);
    return count*2;
}
}
