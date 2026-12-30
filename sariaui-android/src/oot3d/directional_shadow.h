// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace OOT3D::DirectionalShadow {

// Depth-only shadows use a fixed world-space direction, not the moving guest sun.
// Only visible blockers can cast these short, contact-like shadows.
inline constexpr float Reach = 44.f;
inline constexpr float FadeStart = 180.f;
inline constexpr float FadeEnd = 430.f;
inline constexpr float Strength = 0.44f;
// Keep the 6-sample grid from the original effect as the upgrade default.
// Low and High use nested grids across the same reach, not different strengths.
inline constexpr std::array<int, 3> QualityTaps{3, 6, 12};
inline constexpr std::array<unsigned, 3> QualityShortEdges{96, 120, 192};
inline constexpr int DefaultQuality = 1;
inline constexpr int MaxQuality = int(QualityTaps.size()) - 1;
constexpr int ClampQuality(int value) {
    return std::clamp(value, 0, MaxQuality);
}
constexpr int TapCount(int quality) {
    return QualityTaps[ClampQuality(quality)];
}
constexpr unsigned MaskShortEdge(int quality) {
    return QualityShortEdges[ClampQuality(quality)];
}

struct Ray {
    std::array<float, 4> step{}; // clip dx / W scale, clip dy / W scale, distance delta, enabled
    std::array<float, 4> viewport{}; // x, y, width, height in depth pixels
    explicit operator bool() const { return step[3] > 0.f; }
};

inline bool CompatibleDepth(const auto& native, const auto& replay) {
    return native.w_buffer == replay.w_buffer &&
           std::abs(native.offset - replay.offset) <= 1e-5f &&
           std::abs(native.factor - replay.factor) <= 0.015f * std::abs(native.factor);
}

inline Ray MakeRay(const auto& projection, const auto& world_to_view, float clip_x, float clip_y,
                   std::array<float, 4> viewport) {
    constexpr std::array<double, 3> towards_light{0.408248, 0.816497, 0.408248};
    const double w = -projection[3][2];
    // A generalized/oblique W row needs per-pixel reconstruction; skip rather than guess.
    if (!(w > 0.25 && w <= 4.0) || std::abs(projection[3][0]) > 1e-6 ||
        std::abs(projection[3][1]) > 1e-6 || std::abs(projection[3][3]) > 1e-6 ||
        !(clip_x > 0.f && clip_y > 0.f) || !(viewport[2] >= 1.f && viewport[3] >= 1.f) ||
        !std::all_of(viewport.begin(), viewport.end(), [](float x) { return std::isfinite(x); }))
        return {};
    std::array<double, 3> view_dir{};
    for (unsigned row = 0; row < 3; ++row)
        for (unsigned col = 0; col < 3; ++col)
            view_dir[row] += world_to_view[row][col] * towards_light[col];
    std::array<double, 2> clip_dir{};
    for (unsigned row = 0; row < 2; ++row)
        for (unsigned col = 0; col < 3; ++col)
            clip_dir[row] += projection[row][col] * view_dir[col];
    Ray ray{{float(clip_dir[0] * clip_x / w), float(clip_dir[1] * clip_y / w),
             float(-view_dir[2]), 1.f}, viewport};
    if (!std::all_of(ray.step.begin(), ray.step.end(), [](float x) { return std::isfinite(x); }) ||
        std::abs(ray.step[0]) > 16.f || std::abs(ray.step[1]) > 16.f ||
        std::abs(ray.step[2]) > 1.01f)
        return {};
    return ray;
}
} // namespace OOT3D::DirectionalShadow
