// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>

namespace OOT3D::Interpolation {

enum class LayoutBlock : std::uint32_t {
    Secondary = 1u << 0,
    TopScreen = 1u << 1,
    Rotation = 1u << 2,
    Stereo = 1u << 3,
    AdditionalScreen = 1u << 4,
    ColorFill = 1u << 5,
};

// Used by renderer and Android diagnostics. The exact authored replay rules
// still apply: diagnose unsuitable layouts, don't run replay on them.
constexpr std::uint32_t LayoutBlockers(bool secondary, bool top, bool rotated, bool stereo,
                                       bool additional, bool color_fill) {
    std::uint32_t result = 0;
    if (secondary) result |= static_cast<std::uint32_t>(LayoutBlock::Secondary);
    if (!top) result |= static_cast<std::uint32_t>(LayoutBlock::TopScreen);
    if (!rotated) result |= static_cast<std::uint32_t>(LayoutBlock::Rotation);
    if (stereo) result |= static_cast<std::uint32_t>(LayoutBlock::Stereo);
    if (additional) result |= static_cast<std::uint32_t>(LayoutBlock::AdditionalScreen);
    if (color_fill) result |= static_cast<std::uint32_t>(LayoutBlock::ColorFill);
    return result;
}

// Track the last presented layout. When a fade or incompatible layout blocks
// output, the next guest frame does not build discarded private replay images.
// A transition invalidates history once; never present a half-built replay.
class LayoutReplayWork {
public:
    struct Decision {
        bool draw;
        bool reset;
    };

    constexpr Decision Observe(bool requested, std::uint32_t blockers, unsigned epoch) {
        const bool next = requested && blockers == 0;
        const bool reset = next != drawing || epoch != generation;
        drawing = next;
        generation = epoch;
        return {next, reset};
    }

private:
    bool drawing = false;
    unsigned generation = 0;
};

} // namespace OOT3D::Interpolation
