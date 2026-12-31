// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
namespace saria::port {
// Per-session counters, updated on the execution thread only. Preserve the
// four-instruction gap limit separately from the read-only call limit.
struct RecoveryLimits {
    static constexpr U maxGap=4, maxCalls=128;
    static constexpr Wide window=1000000;
    Wide recent[4]{};
    U recoveries{};
    std::atomic<U> slots{};
    Wide calls[maxCalls]{};
    U completed{};
    bool allowCall(Wide elapsed)const {
        return completed<maxCalls || elapsed-calls[completed%maxCalls]>=window;
    }
    void recordCall(Wide elapsed,U n){
        calls[completed++%maxCalls]=elapsed;
        slots.fetch_add(n,std::memory_order_relaxed);
    }
};
}
