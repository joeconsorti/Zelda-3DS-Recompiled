// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "decisions.hpp"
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
    unsigned char* memory{};
    size_t length{};
public:
    Program(std::span<const U> text,const phone::Module& android,
            const std::unordered_map<U,U>& redirects);
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;
    port::RenderJournal* diagnostics{};
    ~Program();
    Status run(Context& c,U pc, U stop=0) const;
    size_t bytes() const { return length; }
};
}
