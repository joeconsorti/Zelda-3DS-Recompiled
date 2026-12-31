// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to DekUI-v2.0.0. Project revision 2026-12-30.
// Adapted from DekUI. Read original text from the player’s own archive.
#pragma once
#include "dialogue_storage.h"
#include "mm3d/price_text_data.h"
namespace MM3D::Prices {
inline constexpr std::array<MessageEdit,2> EuropeanOverrides{{
{0x0bcd,{::MM3D::LocalDialogue::storage+167240,114},{::MM3D::LocalDialogue::storage+167354,114},0x3ffffc14,0x3ffffc28,0x4fe945bbf58a75edULL,0x9f5ab5d7281b6593ULL},
{0x0c8c,{::MM3D::LocalDialogue::storage+167582,112},{::MM3D::LocalDialogue::storage+167694,112},0x3ffffc14,0x3ffffc28,0x46e9fbd1b7ba1b39ULL,0x2438cd815f6c47cbULL},
}};
inline constexpr std::array<MessageEdit,2> EuropeanTripleOverrides{{
{0x0bcd,{::MM3D::LocalDialogue::storage+167240,114},{::MM3D::LocalDialogue::storage+167468,114},0x3ffffc14,0x3ffffc3c,0x4fe945bbf58a75edULL,0x6481702e2f183d31ULL},
{0x0c8c,{::MM3D::LocalDialogue::storage+167582,112},{::MM3D::LocalDialogue::storage+167806,112},0x3ffffc14,0x3ffffc3c,0x46e9fbd1b7ba1b39ULL,0x7fe6e67493d992ddULL},
}};
}
