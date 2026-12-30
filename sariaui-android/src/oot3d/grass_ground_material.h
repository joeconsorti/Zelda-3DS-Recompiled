// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace OOT3D::GrassBladeMaterial {

struct GrassTextureProbe {
    unsigned x, y, rgb444;
};

// Identify a decoded native mip using sparse points spread across the image.
// The table can be derived in either row order. Accept only a consistent match
// across the whole fingerprint and keep placement in the caller's native UVs.
template <std::size_t N, class Sample>
bool MatchesGrassFingerprint(unsigned height, const std::array<GrassTextureProbe, N>& probes,
                             Sample&& sample, bool flip) {
    return std::all_of(probes.begin(), probes.end(), [&](const auto& p) {
        const auto rgb = sample(p.x, flip ? height - 1 - p.y : p.y);
        return ((unsigned(rgb[0] >> 4) << 8) | (unsigned(rgb[1] >> 4) << 4) |
                unsigned(rgb[2] >> 4)) == p.rgb444;
    });
}

template <std::size_t N, class Sample>
bool MatchesGrassFingerprint(unsigned height, const std::array<GrassTextureProbe, N>& probes,
                             Sample&& sample) {
    return MatchesGrassFingerprint(height, probes, sample, false) ||
           MatchesGrassFingerprint(height, probes, sample, true);
}

// Decoded base-mip fingerprints for the two Kakariko Village floor textures.
// Probe colors are quantized to RGB444, well away from quantization boundaries.
// Derived from s01_yuka_01_78900 and s01_yuka_02_83100 (spot01 room 0).
inline constexpr std::array<GrassTextureProbe, 8> VillageLawn{{
    {34, 2, 0xa84}, {24, 215, 0x551}, {115, 149, 0x762}, {230, 74, 0x974},
    {157, 20, 0xb95}, {226, 241, 0xa84}, {177, 157, 0x873}, {93, 114, 0x983},
}};
inline constexpr std::array<GrassTextureProbe, 8> VillageDirtEdge{{
    {52, 19, 0x210}, {212, 108, 0x983}, {95, 90, 0x321}, {207, 44, 0xb95},
    {156, 5, 0x873}, {37, 112, 0x320}, {173, 91, 0xca6}, {108, 58, 0x431},
}};

// Call once when classifying an unknown opaque ETC1 surface. The input may
// follow native PICA or exported-image row order. UVs at placement stay native.
template <class Sample>
unsigned VillageMaterial(unsigned width, unsigned height, Sample sample) {
    if (width != 256 || (height != 128 && height != 256)) return 0;
    const auto& probes = height == 256 ? VillageLawn : VillageDirtEdge;
    if (!MatchesGrassFingerprint(height, probes, sample)) return 0;
    return height == 256 ? 1 : 2;
}

inline float VillageCoverage(unsigned id, float u, float /*v*/,
                             std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    if (id != 1 && (id != 2 || u < 0.5f)) return 0.0f;
    // The village lawn is yellow-olive: its red channel often exceeds green.
    // Separate its yellow/green chroma from the bare brown soil. Apply this
    // test inside the atlas's grassy half as the dirt edge is irregular.
    const float yellow = float(g) - float(b);
    const float hue = yellow / std::max(1.0f, float(r) - float(b));
    return std::clamp((yellow - 38.0f) / 20.0f, 0.0f, 1.0f) *
           std::clamp((hue - 0.63f) / 0.15f, 0.0f, 1.0f);
}

// Decoded spot03 room textures: s03_yuka_02 (room 0 bank/cliff atlas)
// and s03_yuka_03 (room 1 inset stone). Reference: The Models Resource,
// Ocarina of Time 3D, Zora's River, asset 300398. Samples span the images
// and sit away from RGB444 boundaries to tolerate small ETC decoder rounding.
inline constexpr std::array<GrassTextureProbe, 8> RiverBankAtlas{{
    {32, 26, 0x992}, {165, 59, 0xba3}, {222, 40, 0xaa7}, {191, 185, 0x443},
    {45, 163, 0x221}, {91, 244, 0x682}, {222, 213, 0x664}, {120, 118, 0x561},
}};

inline constexpr std::array<GrassTextureProbe, 8> RiverInsetStone{{
    {10, 8, 0x8b2}, {47, 9, 0x691}, {85, 11, 0x451}, {112, 9, 0x570},
    {27, 41, 0x665}, {53, 56, 0x794}, {107, 49, 0x563}, {66, 34, 0x444},
}};

template <class Sample>
unsigned RiverMaterial(unsigned width, unsigned height, Sample&& sample) {
    const bool bank = width == 256 && height == 256;
    if (!bank && !(width == 128 && height == 64)) return 0;
    const auto& probes = bank ? RiverBankAtlas : RiverInsetStone;
    const unsigned id = bank ? 3 : 4;
    if (MatchesGrassFingerprint(height, probes, sample, false)) return id;
    if (MatchesGrassFingerprint(height, probes, sample, true)) return id + 2;
    return 0;
}

inline float RiverCoverage(unsigned id, float u, float v, std::uint8_t /*r*/,
                           std::uint8_t g, std::uint8_t b) {
    if (id < 3 || id > 6) return 0.0f;
    if (id >= 5) v = 1.0f - v;
    // The bank occupies the top left 192x128. Other atlas cells include
    // tree bark and mossy vertical cliffs with similar colors to the lawn.
    if ((id == 3 || id == 5) && (u >= 0.75f || v >= 0.5f)) return 0.0f;
    // Both floor textures use yellow-green grass against gray or cool stone.
    // The chroma ramp follows the painted edges, including the irregular
    // grass around the inset stone, on the identified textures only.
    return std::clamp((float(g) - float(b) - 42.0f) / 38.0f, 0.0f, 1.0f);
}

template <class Sample>
unsigned GroundMaterial(unsigned width, unsigned height, const Sample& sample) {
    const unsigned village = VillageMaterial(width, height, sample);
    return village ? village : RiverMaterial(width, height, sample);
}

inline float GroundCoverage(unsigned id, float u, float v, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    return id <= 2 ? VillageCoverage(id,u,v,r,g,b) : RiverCoverage(id,u,v,r,g,b);
}

} // namespace OOT3D::GrassBladeMaterial
