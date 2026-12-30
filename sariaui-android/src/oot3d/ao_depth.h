// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace OOT3D::AmbientOcclusion {

inline constexpr int DefaultQuality = 0;
inline constexpr unsigned QualityCount = 3;
inline constexpr std::array<unsigned,QualityCount> QualityShortEdges{120,192,288};
constexpr int ClampQuality(int quality) {
    return std::clamp(quality, 0, int(QualityCount) - 1);
}
constexpr unsigned MaskShortEdge(int quality) {
    return QualityShortEdges[ClampQuality(quality)];
}
inline constexpr float FadeStart = 480.f;
inline constexpr float FadeEnd = 1050.f;

struct DepthCurve {
    float offset{}, factor{};
    bool w_buffer{};
};

// The guest writes (clip_z / clip_w * scale + near_offset), multiplied
// by clip_w for W-buffering. For matched perspective rows this reduces
// to offset + factor / view_distance or offset + factor * view_distance.
inline std::optional<DepthCurve> MakeDepthCurve(const auto& projection,
                                               float scale, float near_offset,
                                               bool w_buffer, bool reverse) {
    const double forward_w = -projection[3][2];
    if (!(forward_w > 0.25 && forward_w <= 4.0) ||
        std::abs(projection[3][3]) > 1e-6)
        return {};
    const double slope = projection[2][2] / projection[3][2];
    for (unsigned axis : {0u, 1u}) {
        if (std::abs(projection[3][axis]) > 0.02 * forward_w ||
            std::abs(projection[2][axis] - slope * projection[3][axis]) > 1e-5)
            return {};
    }
    const double constant = near_offset + scale * slope;
    const double numerator = scale * projection[2][3];
    const DepthCurve curve = w_buffer ?
        DepthCurve{float(numerator), float(constant * forward_w), true} :
        DepthCurve{float(constant), float(numerator / forward_w), false};
    const auto derivative = w_buffer ? curve.factor : -curve.factor;
    if (!std::isfinite(curve.offset) || !std::isfinite(curve.factor) ||
        std::abs(curve.factor) < 1e-8 || (reverse ? derivative >= 0.f : derivative <= 0.f))
        return {};
    return curve;
}

} // namespace OOT3D::AmbientOcclusion
