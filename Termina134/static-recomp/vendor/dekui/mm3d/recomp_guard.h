// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#ifndef ZELDA3DS_RECOMP_GUARD_H
#define ZELDA3DS_RECOMP_GUARD_H
#include <cstdint>
#include <optional>
// Validate short hook neighborhoods in the already verified local program.
// Hash the decoded words in instruction order, independent of host byte order.
namespace RecompGuard {
template<class Memory>
bool matches(Memory& memory, std::uint32_t pc, unsigned count, std::uint64_t expected) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (unsigned i=0; i<count; ++i) {
        const std::optional<std::uint32_t> word = memory.Read(pc + 4*i);
        if (!word) return false;
        hash = (hash ^ *word) * 1099511628211ULL;
    }
    return hash == expected;
}
}
#endif
