// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace OOT3D::AndroidHUDDefaults {
inline constexpr float LegacyOverallScale = .60f;
inline constexpr float OverallScale = .65f;
inline constexpr float DPadX = 8.5f;
// The model stores a percentage change and multiplies it by the HUD size.
// Target 125% of the authored D-pad at the Android default HUD size.
inline constexpr float DPadScaleMultiplier = 1.25f;
inline constexpr float LegacyDPadScaleAdjustment =
    100.f * (DPadScaleMultiplier / LegacyOverallScale - 1.f);
inline constexpr float DPadScaleAdjustment = 100.f * (DPadScaleMultiplier / OverallScale - 1.f);

constexpr bool IsBuild17DPadDefault(float x, float y, float scale) {
    return x == 0.f && y == 0.f && scale == 40.f;
}
} // namespace OOT3D::AndroidHUDDefaults
