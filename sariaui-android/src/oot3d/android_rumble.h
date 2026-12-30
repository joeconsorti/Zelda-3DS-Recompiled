// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "oot3d/rumble.h"

namespace OOT3D::Rumble::Android {

// Entry point for the Android controller poll. An enabled preference alone must
// not enable the game hooks if Android did not find an external motor.
inline int Poll(bool has_controller_output, bool game_running) {
    const bool active = has_controller_output && game_running && enabled.load() &&
                        strength.load() > 0;
    output_status = has_controller_output ? 1 : -1;
    sync_impacts_to_present = true; // Saria Android uses Vulkan.
    if (running.exchange(active) && !active)
        Clear();
    return active ? Sample() : 0;
}

} // namespace OOT3D::Rumble::Android
