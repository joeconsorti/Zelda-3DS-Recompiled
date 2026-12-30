// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <atomic>

namespace OOT3D::AndroidMasterVolume {

// Written by Android settings, read by the real-time audio callback.
// Separate pause muting from the saved value so resume cannot overwrite it.
inline std::atomic<int> percent_override{-1};
inline std::atomic<bool> paused{false};

inline void Reset() {
    percent_override.store(-1, std::memory_order_relaxed);
    paused.store(false, std::memory_order_relaxed);
}
inline void SetPercent(int percent) {
    percent_override.store(std::clamp(percent, 0, 100), std::memory_order_relaxed);
}
inline void SetPaused(bool enabled) {
    paused.store(enabled, std::memory_order_relaxed);
}
inline float Effective(float stored) {
    if (paused.load(std::memory_order_relaxed)) return 0.f;
    const int percent = percent_override.load(std::memory_order_relaxed);
    return percent >= 0 ? percent / 100.f : stored;
}
}
