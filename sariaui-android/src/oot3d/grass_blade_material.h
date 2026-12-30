// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace OOT3D::GrassBladeMaterial {

enum class Channel { Green, Blue, Luminance };

struct Rect {
    float left = 0.0f, top = 0.0f, right = 1.0f, bottom = 1.0f;
};

struct Rule {
    unsigned id, width, height;
    std::uint64_t hash;
    Channel channel;
    float input_black, input_white, exponent;
    bool invert;
    float output_white = 1.0f;
    Rect active{};
    float sample_scale = 1.f, sample_offset = 0.f;

    // (u,v) are wrapped coordinates in the decoded texture, including native V flip.
    float Coverage(float u, float v, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t) const;
};

// OOT3D's authored blade sources, from coccofresco/TriAevum at 672d13f:
// tools/oot3d/native_game_runtime/triaevum_product_graphics.inc, Grass.Sources.
// All use material wrap, output black zero and mapper-slot mask 7.
inline constexpr std::array AuthoredRules{
    Rule{1, 256, 256, 0xbe15aff93dfdcd88ULL, Channel::Green, 0.0f, 0.252f, 8.0f, false},
    Rule{2, 128, 128, 0x2321986eb9820c29ULL, Channel::Green, 0.759f, 0.836f, 1.0f, true},
    Rule{3, 256, 256, 0x4b8941fd174516b0ULL, Channel::Green, 0.0f, 0.572f, 8.0f, false},
    Rule{4, 256, 256, 0x0a29e93a3b0742b3ULL, Channel::Green, 0.484f, 0.485f, 8.0f, true},
    Rule{5, 256, 128, 0xbd769b9ce136d73aULL, Channel::Green, 0.498f, 0.499f, 8.0f, true},
    Rule{6, 128, 128, 0xd13528cd4896c851ULL, Channel::Green, 0.503f, 0.504f, 8.0f, true},
    Rule{7, 256, 256, 0x8bbe4b35b0af27a9ULL, Channel::Green, 0.355f, 0.467f, 8.0f, true},
    Rule{8, 256, 256, 0x98d219f9acce7e31ULL, Channel::Green, 0.35f, 0.459f, 1.0f, false},
    Rule{9, 256, 256, 0xcc0f3ad3756aa28bULL, Channel::Green, 0.46f, 0.64f, 0.05f, true},
    Rule{10, 256, 256, 0x7a41e65008d2ea50ULL, Channel::Luminance, 0.64f, 0.842f, 8.0f, true},
    Rule{11, 256, 256, 0xabc341818083dec7ULL, Channel::Luminance, 0.588f, 0.82f, 8.0f, true},
    Rule{12, 256, 256, 0xa580b32083237f97ULL, Channel::Luminance, 0.583f, 0.66f, 2.03f, true},
    Rule{13, 256, 256, 0x887ffba709e21b96ULL, Channel::Green, 0.501f, 0.612f, 3.63f, false},
    Rule{14, 256, 128, 0xfa7cfd29f3dcdabaULL, Channel::Green, 0.654f, 0.936f, 0.05f, true},
    Rule{15, 128, 256, 0xc62b9d278e8bd285ULL, Channel::Green, 0.502f, 0.614f, 8.0f, false},
    Rule{16, 128, 256, 0xa35e3fe6f83ca9c2ULL, Channel::Blue, 0.823f, 0.824f, 0.05f, true},
    Rule{17, 128, 128, 0xd19ab95b18fb3495ULL, Channel::Green, 0.438f, 0.439f, 3.66f, false},
    Rule{18, 128, 128, 0xa475bf5c5bbd4ff8ULL, Channel::Green, 0.735f, 0.833f, 8.0f, true},
    Rule{19, 128, 128, 0x4e80b26cfb20ea87ULL, Channel::Green, 0.455f, 1.0f, 0.05f, true},
    Rule{20, 256, 256, 0x72471d7a6540e0ccULL, Channel::Luminance, 0.573f, 0.626f, 0.05f, true, 0.566f},
    Rule{21, 256, 256, 0xc09d75caf61cc19cULL, Channel::Luminance, 0.655f, 0.656f, 8.0f, true},
    Rule{22, 256, 256, 0x62d5ae1053b31e2eULL, Channel::Blue, 0.859f, 0.86f, 8.0f, true},
    Rule{23, 256, 256, 0x7e5075b79d5c5dcdULL, Channel::Green, 0.527f, 0.557f, 8.0f, false},
    Rule{24, 256, 128, 0x86f3d2415641fc84ULL, Channel::Green, 0.0f, 0.588f, 8.0f, false},
    Rule{25, 256, 128, 0x14dd64ec10e5bbd6ULL, Channel::Luminance, 0.647f, 0.8f, 2.04f, true, 1.0f, {0.5f, 0.0f, 1.0f, 0.5f}},
    Rule{26, 256, 128, 0xaef1174a679fc132ULL, Channel::Green, 0.774f, 0.775f, 2.38f, true, 1.0f, {0.5f, 0.0f, 1.0f, 1.0f}},
    Rule{27, 256, 256, 0xfa446d8abcaa5ce1ULL, Channel::Luminance, 0.63f, 0.631f, 8.0f, true, 1.0f, {0.0f, 0.0f, 0.75f, 0.5f}},
};

// Alternate native base mips of authored grass textures. These measured
// channel transforms map a variant back into the authored mask's range.
// Source: ricachii/mm3d-engine c15e38c2a4, grass_texture_twin_table.cpp.
// For each encoded image use its highest-scoring match above the source's
// 0.60 threshold, just as the reference matcher does.
struct Variant {
    std::uint64_t hash;
    unsigned authored_id;
    float scale, offset;
};
inline constexpr std::array Variants{
    Variant{0x82f73e30e4a98185ULL, 23, 1.030303f, -.0181818008f}, // Zora's River, both rooms
    Variant{0xa7d0268258dff12fULL, 11, 1.08695662f, -.035464637f}, // Lost Woods
    Variant{0xd885db352c997c7bULL, 10, 1.25000012f, -.0401960984f}, // Forest Temple
    Variant{0x4d55228915774530ULL, 10, 1.f, .00784313679f}, // grotto floors
    Variant{0x15cff35f4d5ee3e8ULL, 10, .869565248f, .0397271886f}, // Ganon's Castle
};
inline constexpr auto Rules = [] {
    std::array<Rule, AuthoredRules.size() + Variants.size()> all{};
    std::copy(AuthoredRules.begin(), AuthoredRules.end(), all.begin());
    for (unsigned i = 0; i < Variants.size(); ++i) {
        const auto& variant = Variants[i];
        auto rule = AuthoredRules[variant.authored_id - 1];
        rule.id = unsigned(AuthoredRules.size()) + i + 1;
        rule.hash = variant.hash;
        rule.sample_scale = variant.scale;
        rule.sample_offset = variant.offset;
        all[rule.id - 1] = rule;
    }
    return all;
}();

constexpr bool CandidateDimensions(unsigned w, unsigned h) {
    return ((w == 128 || w == 256) && (h == 128 || h == 256)) || (w == 128 && h == 64);
}

constexpr const Rule* Find(unsigned w, unsigned h, std::uint64_t hash) {
    for (const auto& rule : Rules) {
        if (rule.hash == hash && rule.width == w && rule.height == h) return &rule;
    }
    return nullptr;
}

inline float Rule::Coverage(float u, float v, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t) const {
    if (!(u >= active.left && u <= active.right && v >= active.top && v <= active.bottom))
        return 0.0f;

    // The decoded source channel is eight-bit. Bake each authored response once
    // to keep per-root evaluation to a lookup, even on dense full-field captures.
    static const auto levels = [] {
        std::array<std::array<float, 256>, Rules.size()> table{};
        for (const auto& rule : Rules) {
            for (unsigned i = 0; i < 256; ++i) {
                float sample = (float(i) / 255.0f) * rule.sample_scale + rule.sample_offset;
                if (rule.invert) sample = 1.0f - sample;
                const float t = std::clamp((sample - rule.input_black) /
                                           (rule.input_white - rule.input_black), 0.0f, 1.0f);
                const float level = rule.output_white * std::pow(t, rule.exponent);
                table[rule.id - 1][i] = level > 0.5f / 255.0f ? level : 0.0f;
            }
        }
        return table;
    }();

    const unsigned sample = channel == Channel::Green ? g : channel == Channel::Blue ? b :
        unsigned(std::lround(0.2126 * r + 0.7152 * g + 0.0722 * b));
    return levels[id - 1][sample];
}

} // namespace OOT3D::GrassBladeMaterial
