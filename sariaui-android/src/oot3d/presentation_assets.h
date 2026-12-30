// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "oot3d/dpad_layout.h"
#include "oot3d/map_frame_asset.h"
#include "oot3d/pause_prompt_assets.h"

namespace OOT3D::PresentationAssets {
// Load from the user's local game after the final language is known and before
// the first guest frame. Both frontends must prepare the same presentation assets.
inline void Load(Core::System& system) {
    MapFrame::Load(system); // Also initializes WorldMap and dungeon parchments.
    DPad::Load(system);
    PausePrompts::Load(system); // Includes ocarina prompts and typography.
}
} // namespace OOT3D::PresentationAssets
