// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "recovery_limits.hpp"
#include "fallback_log.hpp"

namespace saria::port {
// One per game session. Only the game thread writes these, including
// nested callbacks. The Android meter reads the cumulative slot count.
struct Emergency : RecoveryLimits {
    FallbackLog log;
    U resume(Context& c,Status reason,Wide elapsed,Wide budget);
};
}
