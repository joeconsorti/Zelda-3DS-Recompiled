// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <vector>
namespace desktop {
// Owned by the play DLL, read synchronously by the launcher while painting.
// No file cache. Source images and digit coverage come from the current game.
struct SlotData {
    std::vector<unsigned> pixels;
    unsigned counted[16]{},count{};
    unsigned digits[10][4096]{};
    float left[10]{},advance[10]{};
    std::uint64_t items{},directions{};
    bool loaded{},light{},menu{};
};
}
