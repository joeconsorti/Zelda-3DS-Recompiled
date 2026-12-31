// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "decisions.hpp"
#include "port/recovery_limits.hpp"
#include <unordered_map>
#include <cstdint>
#include <stdexcept>
#include "port/render_journal.hpp"
namespace saria::win64 {
// Native code is generated only from verified game inputs in memory.
// No absolute addresses are read from a persisted machine-code cache.
class Program {
    std::span<const U> source;
    std::vector<U> offsets;
    std::unordered_map<U,U> thumb;
#ifdef TERMINA_BOOT
    // Translated BLX slot -> original Thumb address (including the mode bit).
    std::unordered_map<U,U> thumbCalls;
#endif
    unsigned char* memory{};
    size_t length{};
    mutable port::RecoveryLimits limits;
    mutable Wide elapsed{};
public:
    Program(std::span<const U> text,const phone::Module& android,
            const std::unordered_map<U,U>& redirects);
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;
    port::RenderJournal* diagnostics{};
    bool enableRecovery{true};
    U recoveredSlots()const{return limits.slots.load(std::memory_order_relaxed);}
    ~Program();
    Status run(Context& c,U pc, U stop=0) const;
    size_t bytes() const { return length; }
};
}
