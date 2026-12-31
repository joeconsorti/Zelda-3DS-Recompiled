// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <compare>
#include <cstdint>
#include <limits>
#include <mutex>

namespace OOT3D::GrassBlades {
inline constexpr int MinPercent = 17, MaxPercent = 300, DefaultPercent = 100;
inline constexpr float Grid = 6.f;
inline constexpr bool DefaultCameraDistance = true;
inline constexpr int MinDistanceUnits=250, DistanceStep=250, DefaultDistanceUnits=900;
inline constexpr int MaxDistanceUnits=std::numeric_limits<int>::max();
inline constexpr int MaxCardPercent=600;
inline constexpr int AutoCards=0, MinCardDistance=250, MaxCardDistance=14000;
inline constexpr int AutoCardMinDistance=5200, AutoCardDistanceFactor=5;
constexpr int ClampCardDistance(int units) {
    return units==AutoCards ? AutoCards : std::clamp(units,MinCardDistance,MaxCardDistance);
}
constexpr int ClampCardDensity(int percent) {
    return percent==AutoCards ? AutoCards : std::clamp(percent,MinPercent,MaxCardPercent);
}
// The prior percent curve is only for migration, never a runtime distance limit.
inline constexpr float LegacyOuterRange=1650.f, LegacyMaxRange=14850.f;
constexpr float LegacyDrawRange(int distance) {
    const int percent=std::clamp(distance,MinPercent,MaxPercent);
    if (percent<=DefaultPercent) return LegacyOuterRange*percent/DefaultPercent;
    const float t=float(percent-DefaultPercent)/(MaxPercent-DefaultPercent);
    return LegacyOuterRange*(1.f+2.f*t+6.f*t*t);
}
constexpr int ClampDistanceUnits(int value) {
    return std::max(value,MinDistanceUnits);
}
constexpr int LegacyDistanceUnits(int percent) {
    return ClampDistanceUnits(int(LegacyDrawRange(percent)+.5f));
}
constexpr int ClampPercent(int value) { return std::clamp(value, MinPercent, MaxPercent); }

struct Settings {
    int density{DefaultPercent}, distance{DefaultDistanceUnits};
    bool full_terrain{}, camera_distance{DefaultCameraDistance};
    int card_density{AutoCards}, card_distance{AutoCards};
    bool automatic_distance{true};
    bool detailed{};
    auto operator<=>(const Settings&) const = default;
    float Spacing() const { return Grid / std::sqrt(3.f * ClampPercent(density) / 100.f); }
    float Range() const { return float(ClampDistanceUnits(distance)); }

    int CardDensity() const {
        return card_density==AutoCards ? ClampPercent(density) : ClampCardDensity(card_density);
    }
    float AutomaticCardRange() const {
        return std::clamp(Range()*AutoCardDistanceFactor,float(AutoCardMinDistance),
                          float(MaxCardDistance));
    }
    float CardRange() const {
        return card_distance==AutoCards ? AutomaticCardRange() : float(ClampCardDistance(card_distance));
    }
};
// The rasterizer takes one coherent copy when a guest frame begins and
// reuses it for every terrain draw and replay. Android writes on settings save.
inline std::mutex tuning_mutex;
inline Settings tuning{};
inline Settings GetSettings() {
    const std::lock_guard lock(tuning_mutex);
    return tuning;
}
inline void SetSettings(Settings settings) {
    settings.density=ClampPercent(settings.density);
    settings.distance=ClampDistanceUnits(settings.distance);
    settings.card_density=ClampCardDensity(settings.card_density);
    settings.card_distance=ClampCardDistance(settings.card_distance);
    const std::lock_guard lock(tuning_mutex);
    tuning=settings;
}
} // namespace OOT3D::GrassBlades
