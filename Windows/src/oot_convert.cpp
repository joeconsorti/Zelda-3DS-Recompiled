// SPDX-License-Identifier: GPL-2.0-or-later
#include "offline/module.hpp"
#include <fstream>
#include <cstring>
namespace saria {
// The portable importer verifies the original revision before calling us.
// This produces a reference module, never an x64 entry point.
extern "C" int compileOOT(const char* bytes, size_t size) try {
    if (!bytes || size != SARIA_INITIAL_BYTES) return 0;
    std::vector<U> input(SARIA_ENTRY_COUNT);
    static_assert(SARIA_ENTRY_COUNT * sizeof(U) <= SARIA_INITIAL_BYTES);
    std::memcpy(input.data(), bytes, input.size()*sizeof(U));
    U literals{}, linked{};
    auto code = buildModule(input, literals, linked);
    auto save=[](const char* name, const std::vector<U>& data) {
        std::ofstream file(name, std::ios::binary);
        file.write(reinterpret_cast<const char*>(data.data()), data.size()*sizeof(U));
        file.close();
        return bool(file);
    };
    return save("entries.bin", code.offsets) && save("arm64.bin", code.words);
} catch (...) { return 0; }
}
