// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to DekUI-v2.0.0. Project revision 2026-12-30.
// Adapted from DekUI. Read original text from the player’s own archive.
#pragma once
#include "dialogue_storage.h"
#include "mm3d/single_screen_text_data.h"
namespace MM3D::SingleScreenText {
inline constexpr std::array<Replacement,2> EuropeanEnglishOverrides{{
    {0x026b,528,0xfaafd1f7099295c7ULL,{::MM3D::LocalDialogue::storage+2850,436},{::MM3D::LocalDialogue::storage+166712,528},0xad4c5fb154849efcULL},
    {0x0e9b,120,0x8a46c553de1ceebcULL,{::MM3D::LocalDialogue::storage+29356,36},{::MM3D::LocalDialogue::storage+167918,120},0x71837f8a25ede882ULL},
}};
}
namespace MM3D::SingleScreenText {
inline constexpr std::array<Replacement,1> EuropeanEnglishStickOverrides{{
    {0x026b,528,0xfaafd1f7099295c7ULL,{::MM3D::LocalDialogue::storage+3286,392},{::MM3D::LocalDialogue::storage+166712,528},0xefaced4d64f31bcbULL},
}};
}
