// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace OOT3D::ProjectedGroundShadow {
// Build a light-space receiver from the native floor collision, not from
// camera depth derivatives. Depth still clips the projection to the visible
// receiver. Use an empty plane for walls, deep drops, and invalid samples.
using Plane = std::array<float,4>;
inline constexpr float LightSlope=0.5f;

inline Plane FloorPlane(float actor_y,float floor_y,std::int16_t x,std::int16_t y,
                        std::int16_t z) {
    const float gap=actor_y-floor_y;
    const float length2=float(x)*x+float(y)*y+float(z)*z;
    const float ny=float(y);
    const float denom=ny+LightSlope*(float(x)+float(z));
    if (!std::isfinite(gap) || gap< -1.5f || gap>68.f || length2<1020000000.f ||
        length2>1130000000.f || ny<17400.f || denom<0.33f*ny)
        return {};
    const float slope_x=-float(x)/denom, slope_z=-float(z)/denom;
    if (slope_x*slope_x+slope_z*slope_z>4.f) return {};
    return {slope_x,slope_z,-gap*ny/denom,1.f};
}

template<class M,class ValidPointer>
Plane ReadFloor(M& memory,std::uint32_t player,float actor_y,ValidPointer valid_pointer) {
    const auto poly=memory.Read(player+0x7c);
    const auto height=memory.Read(player+0x84);
    if (!poly || !height || !valid_pointer(*poly,0x14)) return {};
    // OoT3D CollisionPoly::norm at +0x0a (aligned reads). Dynamic collision
    // publishes the same fixed normal in its base CollisionPoly.
    const auto nx=memory.Read(*poly+0x08), yz=memory.Read(*poly+0x0c);
    if (!nx || !yz) return {};
    const auto s16=[](std::uint32_t v){return std::bit_cast<std::int16_t>(std::uint16_t(v));};
    return FloorPlane(actor_y,std::bit_cast<float>(*height),s16(*nx>>16),
                      s16(*yz),s16(*yz>>16));
}
}
