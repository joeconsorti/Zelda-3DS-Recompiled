// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "api.hpp"
namespace saria {
// Caller owns the immutable mapping. Validate once, then look up UTF-8 names.
struct Assets {
    const unsigned char* data{};
    U count{};
    Wide bytes{};
    // Payload offset of the first key at or after path, or the end of the pack.
    Wide lowerBoundOffset(const char* path)const;
};
extern "C" {
__attribute__((visibility("default"))) bool saria_open_assets(Assets* out,const void* data,Wide bytes);
__attribute__((visibility("default"))) const unsigned char* saria_asset(
    const Assets* assets,const char* path,Wide* size);
}
}
