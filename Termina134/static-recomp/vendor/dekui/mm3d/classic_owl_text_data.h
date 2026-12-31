// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to DekUI-v2.0.0. Project revision 2026-12-30.
// Adapted from DekUI. Read original text from the player’s own archive.
#pragma once
#include "dialogue_storage.h"
#include <array>
#include <cstdint>
#include <string_view>
namespace MM3D::SingleScreenText {
inline constexpr unsigned ClassicOwlPageCount = 5;
inline constexpr std::array<Replacement,1> ClassicOwlReplacements{{
    {0x0c01,1024,0x5190daa28e5f9fdfULL,{::MM3D::LocalDialogue::storage+26414,826},{::MM3D::LocalDialogue::storage+25122,1024},0x20f6dab954794699ULL},
}};
}
