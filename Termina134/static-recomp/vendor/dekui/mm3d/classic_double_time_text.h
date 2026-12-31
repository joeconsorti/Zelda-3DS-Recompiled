// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to DekUI-v2.0.0. Project revision 2026-12-30.
// Adapted from DekUI. Read original text from the player’s own archive.
#pragma once
#include "dialogue_storage.h"
#include <array>
#include <string_view>
namespace MM3D::ClassicDoubleTime {
inline constexpr std::string_view OriginalText{::MM3D::LocalDialogue::storage+37488,84};
inline constexpr std::array<std::string_view,5> Questions{{
    {::MM3D::LocalDialogue::storage+37572,84},
    {::MM3D::LocalDialogue::storage+37656,84},
    {::MM3D::LocalDialogue::storage+37740,84},
    {::MM3D::LocalDialogue::storage+37824,84},
    {::MM3D::LocalDialogue::storage+37908,84},
}};
}
