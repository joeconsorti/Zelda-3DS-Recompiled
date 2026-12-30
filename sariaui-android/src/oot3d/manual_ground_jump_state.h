// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <atomic>

namespace OOT3D::GroundJump {
inline std::atomic<bool> enabled{false};
inline std::atomic<bool> supported{false};
// Pause slot layouts use this without importing any guest input or HUD code.
inline bool SlotEnabled() {
    return enabled.load(std::memory_order_relaxed) && supported.load(std::memory_order_relaxed);
}
} // namespace OOT3D::GroundJump
