// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>

namespace OOT3D::Android {

// With identical formats and extents, every destination pixel maps to the
// center of the corresponding source texel. No interpolation or format
// conversion belongs in that transfer.
constexpr bool CanCopyPresentation(std::uint32_t source_width, std::uint32_t source_height,
                                   std::uint32_t target_width, std::uint32_t target_height,
                                   bool formats_match) {
    return formats_match && source_width == target_width && source_height == target_height;
}

} // namespace OOT3D::Android
