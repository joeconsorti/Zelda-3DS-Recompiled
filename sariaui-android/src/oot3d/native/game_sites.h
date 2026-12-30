// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../../../static-recomp/phone/native.hpp"
#include "oot3d/day_night_cycle.h"

namespace OOT3D::NativePrototype {
inline constexpr std::uint32_t HeapSizeSVC = 0xfff7e4;
struct GameServices {
    DayNightCycle::Sites clock;
    std::vector<saria::phone::GameSite> sites;
    std::vector<saria::phone::GameGap> gaps;
};
// The caller first checks the SHA-256 of the entire US Rev 1 text segment.
GameServices PrepareGameServices(std::span<const std::uint8_t> text, bool lights);
std::vector<std::uint32_t> PrepareRandomizerText(std::span<const std::uint8_t> text, GameServices& plan);
}
