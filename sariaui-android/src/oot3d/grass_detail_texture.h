// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace OOT3D::GrassDetail {

constexpr bool CandidateDimensions(unsigned width, unsigned height) {
    return (width == 128 && height == 128) ||
           (width == 256 && (height == 128 || height == 256));
}

// TriAevum's published product grass source identities, which its runtime
// resolves against native encoded base mip bytes (despite the JSON field name).
// Only identifiers are used; there are no external assets or placement rules.
struct MaterialKey {
    unsigned width, height;
    std::uint64_t hash;
};
inline constexpr std::array MaterialKeys{
    MaterialKey{256, 256, 0xbe15aff93dfdcd88ULL},
    MaterialKey{128, 128, 0x2321986eb9820c29ULL},
    MaterialKey{256, 256, 0x4b8941fd174516b0ULL},
    MaterialKey{256, 256, 0x0a29e93a3b0742b3ULL},
    MaterialKey{256, 128, 0xbd769b9ce136d73aULL},
    MaterialKey{128, 128, 0xd13528cd4896c851ULL},
};

constexpr std::uint64_t NativeBaseHash(std::span<const std::uint8_t> bytes) {
    // The reference renderer's offset is intentionally not canonical FNV.
    std::uint64_t hash = 1469598103934665603ULL;
    for (const auto byte : bytes)
        hash = (hash ^ byte) * 1099511628211ULL;
    return hash;
}

constexpr bool KnownMaterial(unsigned width, unsigned height, std::uint64_t hash) {
    for (const auto& item : MaterialKeys)
        if (item.width == width && item.height == height && item.hash == hash)
            return true;
    return false;
}

constexpr bool OpaqueWorldMaterial(bool grass_enabled, bool matched_texture,
                                   bool writes_depth, bool alpha_blend, bool shadow, bool menu) {
    return grass_enabled && matched_texture && writes_depth && !alpha_blend && !shadow && !menu;
}

} // namespace OOT3D::GrassDetail
