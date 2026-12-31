// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to DekUI-v2.0.0. Project revision 2026-12-30.
// Adapted from DekUI. Read original text from the player’s own archive.
#pragma once
#include "dialogue_storage.h"
#include <array>
#include <string_view>
#include <cstdint>
namespace MM3D::ClassicLocalizedText {
struct Dialogue {unsigned language; std::string_view original, classic, returned; std::uint64_t original_hash, classic_hash, return_hash; std::string_view song; std::array<std::string_view,5> questions;};
inline constexpr std::array<Dialogue,2> Dialogues{{
    {4,{::MM3D::LocalDialogue::storage+81590,1536},{::MM3D::LocalDialogue::storage+83126,796},{::MM3D::LocalDialogue::storage+83922,268},0x540b9b78b2edc4abULL,0x8cd625fdc1e31a41ULL,0xb77944ec3be34c8dULL,{::MM3D::LocalDialogue::storage+94888,128},{{{::MM3D::LocalDialogue::storage+95016,128},{::MM3D::LocalDialogue::storage+95144,128},{::MM3D::LocalDialogue::storage+95272,128},{::MM3D::LocalDialogue::storage+95400,128},{::MM3D::LocalDialogue::storage+95528,128}}}},
    {8,{::MM3D::LocalDialogue::storage+137852,1536},{::MM3D::LocalDialogue::storage+139388,738},{::MM3D::LocalDialogue::storage+140126,264},0xd8a3578571ea9bd3ULL,0x8deb5c2d46017f7cULL,0x28634427ffd151e9ULL,{::MM3D::LocalDialogue::storage+151210,128},{{{::MM3D::LocalDialogue::storage+151338,128},{::MM3D::LocalDialogue::storage+151466,128},{::MM3D::LocalDialogue::storage+151594,128},{::MM3D::LocalDialogue::storage+151722,128},{::MM3D::LocalDialogue::storage+151850,128}}}},
}};
}
