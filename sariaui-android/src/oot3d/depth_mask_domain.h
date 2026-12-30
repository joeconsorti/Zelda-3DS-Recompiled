// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

namespace OOT3D::DepthMask {

struct Rect {
    std::uint32_t left{}, bottom{}, right{}, top{};
    constexpr std::uint64_t Area() const {
        return right>left && top>bottom ? std::uint64_t(right-left)*(top-bottom) : 0;
    }
    constexpr bool operator==(const Rect&) const=default;
};

constexpr Rect Intersect(Rect a,Rect b) {
    return {std::max(a.left,b.left),std::max(a.bottom,b.bottom),
        std::min(a.right,b.right),std::min(a.top,b.top)};
}

constexpr std::optional<std::array<float,4>> TexelBounds(Rect written,Rect destination,
                                                        unsigned width,unsigned height) {
    const auto source=Intersect(Intersect(written,destination),{0,0,width,height});
    // At least two texels in both directions for stable finite differences.
    if (!source.Area() || source.right-source.left<2 || source.top-source.bottom<2) return {};
    return std::array{float(source.left)/width,float(source.bottom)/height,
                      float(source.right)/width,float(source.top)/height};
}

inline constexpr int AutomaticResolution = 0;
inline constexpr int MinResolution = 32;
inline constexpr int ResolutionStep = 32;

constexpr int ClampResolution(int requested) {
    return requested <= AutomaticResolution ? AutomaticResolution : std::max(requested, MinResolution);
}
constexpr unsigned ResolveResolution(int requested, unsigned legacy_edge) {
    const int resolution = ClampResolution(requested);
    return resolution == AutomaticResolution ? legacy_edge : unsigned(resolution);
}

constexpr unsigned ActiveShortEdge(bool ao,unsigned ao_edge,bool shadows,unsigned shadow_edge) {
    return std::max(ao?ao_edge:0u,shadows?shadow_edge:0u);
}

constexpr std::array<unsigned,2> MaskSize(unsigned width, unsigned height, unsigned edge,
                                           unsigned attachment_limit = 8192,
                                           bool legacy_area = true) {
    if (!width || !height || !edge || !attachment_limit) return {};
    const auto short_side=std::min(width,height),long_side=std::max(width,height);
    const auto scale=std::min({1.0, double(edge)/short_side,
                              legacy_area ? (double(edge)*5.0/3.0)/long_side : 1.0,
                              double(attachment_limit)/long_side});
    // Avoid reporting 415 px when a mathematically exact 416 px step lands
    // one floating-point ULP below the integer.
    constexpr double epsilon = 1.e-9;
    return {std::max(1u,unsigned(width*scale + epsilon)),
            std::max(1u,unsigned(height*scale + epsilon))};
}

// Auto keeps the pre-tuning widescreen budget. An explicit short edge is a
// real pixel target even on tall/wide oriented depth surfaces.
constexpr std::array<unsigned,2> TuningMaskSize(unsigned width,unsigned height,unsigned attachment_limit,
    bool ao,int ao_resolution,unsigned ao_auto,bool shadows,int shadow_resolution,unsigned shadow_auto) {
    const auto pick=[&](bool enabled,int requested,unsigned baseline) {
        return MaskSize(width,height,enabled?ResolveResolution(requested,baseline):0,
                        attachment_limit,requested<=AutomaticResolution);
    };
    const auto a=pick(ao,ao_resolution,ao_auto), b=pick(shadows,shadow_resolution,shadow_auto);
    return std::uint64_t(a[0])*a[1]>=std::uint64_t(b[0])*b[1]?a:b;
}

// A separate AO prepass wins when the shadow mask substantially oversamples
// AO. Avoid another render-pass break when the two pixel budgets are similar.
constexpr bool SeparateAmbientResolution(std::array<unsigned,2> ambient,
                                         std::array<unsigned,2> shadow) {
    const auto a=std::uint64_t(ambient[0])*ambient[1], b=std::uint64_t(shadow[0])*shadow[1];
    return a && b>=4*a;
}

inline constexpr float EdgeGuard=1.25f;
inline constexpr float EdgeFade=4.f;
constexpr float Feather(std::array<float,2> p,std::array<float,4> bounds,std::array<float,2> mask_texel) {
    const float x=std::min(p[0]-bounds[0],bounds[2]-p[0])/mask_texel[0];
    const float y=std::min(p[1]-bounds[1],bounds[3]-p[1])/mask_texel[1];
    const float t=std::clamp((std::min(x,y)-EdgeGuard)/(EdgeFade-EdgeGuard),0.f,1.f);
    return t*t*(3.f-2.f*t);
}

} // namespace OOT3D::DepthMask
