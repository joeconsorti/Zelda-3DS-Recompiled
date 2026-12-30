// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "oot3d/interpolation_state.h"

namespace OOT3D::Interpolation::Android {
struct RendererPreferences {
    bool hardware_shaders, vsync;
};

inline RendererPreferences Apply(int mode, int fps, bool match_display, RendererPreferences original) {
    mode = std::clamp(mode, 0, 2);
    const bool active = mode != 0;
    cpu_vertices = mode == 1;
    target_fps = std::clamp(fps, 30, 120);
    match_refresh_rate = match_display;
#ifdef ANDROID
    android_budget_fps = 0;
#endif
    enabled = active;
    present_60 = active;
    ++generation;
    return active ? RendererPreferences{mode == 2, true} : original;
}

struct PresentationCounts {
    std::atomic<std::uint64_t> accepted{}, intermediate{};
    void Submit(bool generated) {
        if (generated) intermediate.fetch_add(1, std::memory_order_relaxed);
        accepted.fetch_add(1, std::memory_order_release);
    }
    void Reset() {
        intermediate.store(0, std::memory_order_relaxed);
        accepted.store(0, std::memory_order_release);
    }
};
inline PresentationCounts presentation;
} // namespace OOT3D::Interpolation::Android
