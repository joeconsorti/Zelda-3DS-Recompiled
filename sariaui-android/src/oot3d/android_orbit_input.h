// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "oot3d/orbit_camera.h"
#include "oot3d/interpolation_state.h"
#include <bit>
#include <cstdint>

namespace OOT3D::OrbitCamera::Android {

using Axes = std::array<float, 2>;
static_assert(sizeof(Axes) == sizeof(std::uint64_t));
// One pair per touch sample. The physical C-stick remains on the configured
// input profile and cannot overwrite an active touch gesture (or vice versa).
inline std::atomic<std::uint64_t> touch{std::bit_cast<std::uint64_t>(Axes{})};

inline std::atomic<std::uint64_t> face_drag{std::bit_cast<std::uint64_t>(Axes{})};

inline void Update(std::atomic<std::uint64_t>& target, float x, float screen_y) {
    // The C-stick frontend convention is down-positive; the guest uses up-positive.
    const Axes value = std::isfinite(x) && std::isfinite(screen_y)
        ? Axes{std::clamp(x, -1.f, 1.f), std::clamp(-screen_y, -1.f, 1.f)} : Axes{};
    target = std::bit_cast<std::uint64_t>(value);
}

inline void Touch(float x, float screen_y) { Update(touch, x, screen_y); }
inline void FaceDrag(float x, float screen_y) { Update(face_drag, x, screen_y); }

inline void ClearTouch() {
    Touch(0, 0);
    FaceDrag(0, 0);
}

inline Axes DragInput(bool permitted) {
    if (!permitted || !enabled.load()) return {};
    const auto value = std::bit_cast<Axes>(face_drag.load());
    return Stick(value[0], value[1]) == Axes{} ? Axes{} : value;
}

template<class M> bool FirstPersonPlayerAim(M& memory) {
    const auto play = memory.Read(0x5043e0).value_or(0);
    if (!TitleScreen::Pointer(play,0x5f14) || Half(memory,play+0xa64)!=0) return false;
    const U32 camera = play+0x364;
    const auto player = memory.Read(camera+0xd8).value_or(0);
    const auto game = memory.Read(0x588e3c).value_or(~0u);
    return (game==0 || game==3) && memory.Read(camera+0xd4)==play &&
           TitleScreen::Pointer(player,0x1718) &&
           Interpolation::FirstPersonMode(Half(memory,camera+0x18c));
}

inline Axes Read(float physical_x, float physical_y, bool allowed, bool drag_permitted = true) {
    if (!allowed) return {};
    const auto gesture = DragInput(drag_permitted);
    if (gesture != Axes{}) return gesture;
    const auto value = std::bit_cast<Axes>(touch.load());
    // Use the same radial boundary as native OrbitCamera::Hook. The hook will
    // apply that deadzone once, so pass the original sample here.
    if (value != Axes{} && Stick(value[0], value[1]) != Axes{}) return value;
    return {physical_x, physical_y};
}

} // namespace OOT3D::OrbitCamera::Android
