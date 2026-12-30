// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string_view>

namespace OOT3D::GrassDetail {

// Original UV-locked material detail; no extra texture reads or geometry.
// Fade before the periodic tufts become subpixel to avoid motion shimmer.
inline constexpr std::string_view BlendSource = R"(
vec2 grass_grid = texcoord0 * vec2(20.0, 18.0);
vec2 grass_footprint = fwidth(grass_grid);
float grass_visibility = 1.0 - smoothstep(0.15, 0.55, max(grass_footprint.x, grass_footprint.y));
vec2 grass_cell = floor(grass_grid);
vec2 grass_uv = fract(grass_grid);
float grass_rand = fract(dot(grass_cell, vec2(0.381966, 0.618034)));
float grass_height = 0.3 + grass_rand * 0.5;
float grass_mid = 0.26 + grass_rand * 0.37 + (grass_rand - 0.5) * grass_uv.y * 0.4;
float grass_coverage = (1.0 - smoothstep(0.025, 0.075,
    abs(grass_uv.x - grass_mid) / max(0.24, 1.0 - grass_uv.y))) *
    (1.0 - smoothstep(grass_height - 0.10, grass_height, grass_uv.y)) *
    smoothstep(0.02, 0.14, grass_uv.y);
// Mixed materials can include bare paths. Leave non-green texels alone.
float grass_green = combiner_output.g - max(combiner_output.r, combiner_output.b);
float grass_variation = grass_coverage * (grass_uv.y - 0.36) * smoothstep(-0.02, 0.07, grass_green);
combiner_output.rgb = clamp(combiner_output.rgb *
    (1.0 + 0.22 * grass_visibility * grass_variation), 0.0, 1.0);
)";

} // namespace OOT3D::GrassDetail
