// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include "fallback_log.hpp"

namespace saria::port {
// One per game session. Only the game thread writes these, including
// nested callbacks. The Android meter reads the cumulative slot count.
struct Emergency {
    static constexpr U maxGap=4;
    static constexpr Wide window=1000000;
    Wide recent[4]{};
    U recoveries{};
    std::atomic<U> slots{};
    FallbackLog log;
    U resume(Context& c,Status reason,Wide elapsed,Wide budget);
};
}
