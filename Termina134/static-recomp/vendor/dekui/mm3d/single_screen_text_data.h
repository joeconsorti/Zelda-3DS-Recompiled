// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to DekUI-v2.0.0. Project revision 2026-12-30.
// Adapted from DekUI. Read original text from the player’s own archive.
#pragma once
#include "dialogue_storage.h"
#include <array>
#include <cstdint>
#include <string_view>
namespace MM3D::SingleScreenText {
struct Replacement {std::uint16_t id;std::uint32_t size;std::uint64_t hash;std::string_view text;std::string_view original;std::uint64_t edited_hash;};
inline constexpr std::array<Replacement,13> Replacements{{
    {0x003e,308,0xb24390b5ffb59341ULL,{::MM3D::LocalDialogue::storage+308,252},{::MM3D::LocalDialogue::storage+0,308},0xaad398973ded3bf9ULL},
    {0x0043,252,0x562e89200b8c6eeaULL,{::MM3D::LocalDialogue::storage+812,244},{::MM3D::LocalDialogue::storage+560,252},0xf278495fe30a9267ULL},
    {0x0078,488,0xb873c6580fc7cddbULL,{::MM3D::LocalDialogue::storage+1786,358},{::MM3D::LocalDialogue::storage+1298,488},0xf39e62f2258fc575ULL},
    {0x00ff,92,0xe2a8fb69aece7167ULL,{::MM3D::LocalDialogue::storage+2236,78},{::MM3D::LocalDialogue::storage+2144,92},0x5d5fbd59668bca78ULL},
    {0x026b,536,0xac6e9c3a88bf83a7ULL,{::MM3D::LocalDialogue::storage+2850,436},{::MM3D::LocalDialogue::storage+2314,536},0x88b4292c8051567cULL},
    {0x0270,312,0x34e13749040368a8ULL,{::MM3D::LocalDialogue::storage+3990,310},{::MM3D::LocalDialogue::storage+3678,312},0x5576f8b7a8438bb8ULL},
    {0x033f,734,0x5fd2b9b86697ab61ULL,{::MM3D::LocalDialogue::storage+5034,676},{::MM3D::LocalDialogue::storage+4300,734},0x9675a841fd2d4642ULL},
    {0x09e3,192,0x7558e8c879b990bcULL,{::MM3D::LocalDialogue::storage+21380,192},{::MM3D::LocalDialogue::storage+21188,192},0x34384d9515907b10ULL},
    {0x0e9b,106,0xddf140cf9705340bULL,{::MM3D::LocalDialogue::storage+29356,36},{::MM3D::LocalDialogue::storage+29250,106},0x4cc2c83336a83e52ULL},
    {0x1bae,162,0x7c3cd0548d6e090aULL,{::MM3D::LocalDialogue::storage+38154,156},{::MM3D::LocalDialogue::storage+37992,162},0x49fe6a236fbdc139ULL},
    {0x1d18,278,0x0be7deb70fc7b2c0ULL,{::MM3D::LocalDialogue::storage+41098,274},{::MM3D::LocalDialogue::storage+40820,278},0xd0c9b088c1bf468cULL},
    {0x2056,130,0x3815d4b0c3cdd4cdULL,{::MM3D::LocalDialogue::storage+41758,96},{::MM3D::LocalDialogue::storage+41628,130},0xe19f4a93f64f9aedULL},
    {0x575b,24,0xfa907b929bf9637aULL,{::MM3D::LocalDialogue::storage+51148,16},{::MM3D::LocalDialogue::storage+51124,24},0x011c172d7275e37aULL},
}};
}
namespace MM3D::SingleScreenText {
inline constexpr std::array<Replacement,4> StickReplacements{{
    {0x0043,252,0x562e89200b8c6eeaULL,{::MM3D::LocalDialogue::storage+1056,242},{::MM3D::LocalDialogue::storage+560,252},0xbd38ec291ee2d414ULL},
    {0x026b,536,0xac6e9c3a88bf83a7ULL,{::MM3D::LocalDialogue::storage+3286,392},{::MM3D::LocalDialogue::storage+2314,536},0xe87a7b5829e4432bULL},
    {0x09e3,192,0x7558e8c879b990bcULL,{::MM3D::LocalDialogue::storage+21572,188},{::MM3D::LocalDialogue::storage+21188,192},0xbdd4f06ad9e28de9ULL},
    {0x1d18,278,0x0be7deb70fc7b2c0ULL,{::MM3D::LocalDialogue::storage+41372,256},{::MM3D::LocalDialogue::storage+40820,278},0x3c603366e8500d6bULL},
}};
}
