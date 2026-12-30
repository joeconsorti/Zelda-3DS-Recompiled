// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <optional>
#include "oot3d/grass_blade_settings.h"

namespace OOT3D::GrassBlades {

struct Vertex {
    float x{}, y{}, z{}, u{}, v{};
};
using Triangle = std::array<Vertex, 3>;
struct Instance {
    std::array<float, 3> base;
    float height, width, angle, phase, shade;
};
static_assert(sizeof(Instance) == 8 * sizeof(float));

struct ScanBounds {float left,front,right,back;};
inline constexpr float WorldCoordinateLimit=1000000.f;

// Use a common world-space lattice, so traversing a room never re-seeds
// its roots; capture order and camera orientation don't drive the wind.
inline std::uint32_t CellHash(std::int32_t x, std::int32_t z) {
    auto h = (std::uint32_t(x) * 0x9e3779b9u) ^ (std::uint32_t(z) * 0x85ebca6bu);
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    return h ^ (h >> 16);
}

inline std::uint32_t ShapeSeed(int x,int z) { return CellHash(z+1789,x-761); }

inline float Field(std::uint32_t h, unsigned shift) {
    return float((h >> shift) & 255u) / 255.f;
}

inline float Edge(const Vertex& a, const Vertex& b, float x, float z) {
    return (b.x - a.x) * (z - a.z) - (b.z - a.z) * (x - a.x);
}

inline bool Inside(float side, const Vertex& a, const Vertex& b) {
    // Shared triangle edges belong to exactly one triangle.
    return side > 0.f || (side == 0.f && (b.z > a.z || (b.z == a.z && b.x < a.x)));
}

inline constexpr float MaxCardHalfWidth = 29.f;

// Encode the common frame axis in each far instance so a replay projects the
// very same grounded strip. The 32-byte native blade layout is unchanged.
struct CardAxis {
    int code;
    std::array<float,2> right;
    static CardAxis From(std::array<float,2> direction) {
        const bool z_major=std::abs(direction[1])>std::abs(direction[0]);
        const float major=direction[z_major], minor=direction[!z_major];
        const int q=int(std::lround(511.f*minor/std::abs(major)));
        const float m=major<0.f ? -1.f : 1.f, n=q/511.f;
        const float length=std::hypot(m,n);
        return {((2*int(z_major)+int(major<0.f))<<10) | (q+512),
                { (z_major?n:m)/length, (z_major?m:n)/length }};
    }
    float WithSlope(float gradient) const {
        return float(code + 4096*(2048+int(std::lround(2047.f*std::clamp(gradient,-1.f,1.f)))));
    }
};

// Slice one logical meadow clump at triangle edges; neighboring triangles,
// including separate draw calls, use the identical world root, UV and seed.
struct CardGround {
    struct EdgePlane { float x,z,nx,nz; };
    std::array<EdgePlane,3> edges{};
    float gradient=0.f;
    std::array<float,3> direction{};
    CardGround(const Triangle& tri, CardAxis axis) {
        const float winding=Edge(tri[0],tri[1],tri[2].x,tri[2].z);
        for (unsigned i=0;i<3;++i) {
            const auto& p=tri[i];const auto& q=tri[(i+1)%3];
            const float sign=winding<0.f?-1.f:1.f;
            edges[i]={p.x,p.z,sign*(p.z-q.z),sign*(q.x-p.x)};
            direction[i]=edges[i].nx*axis.right[0]+edges[i].nz*axis.right[1];
        }
        if (std::abs(winding)<.01f) return;
        const auto& [a,b,c]=tri;
        const float dx=((b.y-a.y)*(c.z-a.z)-(c.y-a.y)*(b.z-a.z))/winding;
        const float dz=((b.x-a.x)*(c.y-a.y)-(c.x-a.x)*(b.y-a.y))/winding;
        gradient=dx*axis.right[0]+dz*axis.right[1];
    }
    std::optional<float> Span(const Instance& card) const {
        const float half=-card.width;
        float lo=-half,hi=half;
        for (unsigned i=0;i<3;++i) {
            const auto& e=edges[i];
            const float d=e.nx*(card.base[0]-e.x)+e.nz*(card.base[2]-e.z);
            if (std::abs(direction[i])<1.e-8f) {
                // A strip exactly along a shared edge belongs to one half.
                if (d<0.f || (d==0.f && !(e.nx<0.f || (e.nx==0.f && e.nz<0.f)))) return {};
            } else if (direction[i]>0.f) lo=std::max(lo,-d/direction[i]);
            else hi=std::min(hi,-d/direction[i]);
        }
        if (!(lo<hi)) return {};
        // Round inward. A shared cut can lose at most one 1/4095-width bin.
        const int left=int(std::ceil((lo/half+1.f)*2047.5f));
        const int right=int(std::floor((hi/half+1.f)*2047.5f));
        if (left>=right) return {};
        return float(left | (right<<12));
    }
};

// Mask(u,v) returns coverage for the source terrain material, including
// its sampler's wrap mode and bare-path exclusions; never infer from color
// on the composited screen. No pixels or assets are persisted here.
template<bool Cards=false,class Mask,class Emit>
inline void PlaceEach(Triangle tri,ScanBounds bounds,float grid,const Mask& mask,Emit emit,int density=DefaultPercent) {
    if (!std::isfinite(bounds.left) || !std::isfinite(bounds.front) ||
        !std::isfinite(bounds.right) || !std::isfinite(bounds.back) ||
        !std::isfinite(grid) || grid<2.f || grid>(Cards?256.f:9.f)) return;
    for (const Vertex& v : tri) {
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) ||
            !std::isfinite(v.u) || !std::isfinite(v.v) ||
            std::max({std::abs(v.x), std::abs(v.y), std::abs(v.z)}) > WorldCoordinateLimit)
            return;
    }
    float projected_area = Edge(tri[0], tri[1], tri[2].x, tri[2].z);
    if (projected_area < 0.f) {
        std::swap(tri[1], tri[2]); // Room material draws may arrive in either winding.
        projected_area = -projected_area;
    }
    if (projected_area < 0.01f) return;
    const auto& [a, b, c] = tri;
    const float normal_x = (b.z-a.z)*(c.y-a.y) - (b.y-a.y)*(c.z-a.z);
    const float normal_z = (b.y-a.y)*(c.x-a.x) - (b.x-a.x)*(c.y-a.y);
    // Project only onto ground-like slopes (< ~42 degrees), never walls.
    if (std::hypot(normal_x, normal_z) > 0.9f * projected_area) return;

    const auto cell_floor=[grid](float x){return int(std::floor(x/grid));};
    // A logical card can straddle this triangle even with its center outside.
    constexpr float pad=Cards ? MaxCardHalfWidth : 0.f;
    const float left=std::max(bounds.left,std::min({a.x,b.x,c.x})-pad);
    const float right=std::min(bounds.right,std::max({a.x,b.x,c.x})+pad);
    const float front=std::max(bounds.front,std::min({a.z,b.z,c.z})-pad);
    const float back=std::min(bounds.back,std::max({a.z,b.z,c.z})+pad);
    if (left>=right || front>=back) return;
    const float inv_area=1.f/projected_area;
    const float card_fill=Cards?float(ClampCardDensity(density))/100.f:0.f;
    const int last_z=cell_floor(back),last_x=cell_floor(right);
    for (int iz=cell_floor(front);iz<=last_z;++iz) {
        for (int ix=cell_floor(left);ix<=last_x;++ix) {
            const auto h = CellHash(ix, iz);
            const float x = (ix + 0.05f + 0.9f * Field(h, 0)) * grid;
            const float z = (iz + 0.05f + 0.9f * Field(h, 8)) * grid;
            if (x < left || x >= right || z < front || z >= back) continue;
            const float ea = Edge(b,c,x,z), eb = Edge(c,a,x,z), ec = Edge(a,b,x,z);
            const bool inside=Inside(ea,b,c) && Inside(eb,c,a) && Inside(ec,a,b);
            if (!Cards && !inside) continue;
            const auto shape = ShapeSeed(ix,iz);
            const float wa = ea * inv_area, wb = eb * inv_area, wc = ec * inv_area;
            float u=wa*a.u + wb*b.u + wc*c.u, v=wa*a.v + wb*b.v + wc*c.v;
            const float center_u=u, center_v=v;
            float card_width=0.f;
            bool uncut=false;
            if constexpr (Cards) {
                card_width=23.f+6.f*Field(shape,24);
                const float radius2=card_width*card_width;
                uncut=inside;
                float closest=std::numeric_limits<float>::infinity();
                for (unsigned i=0;i<3;++i) {
                    const auto& p=tri[i];const auto& q=tri[(i+1)%3];
                    const float dx=q.x-p.x,dz=q.z-p.z,len2=dx*dx+dz*dz;
                    if (inside) {
                        const float edge=Edge(p,q,x,z);
                        uncut &= edge*edge>=radius2*len2;
                    } else {
                        const float t=std::clamp(((x-p.x)*dx+(z-p.z)*dz)/len2,0.f,1.f);
                        const float ex=x-(p.x+t*dx), ez=z-(p.z+t*dz);
                        const float d=ex*ex+ez*ez;
                        if (d<closest) {
                            closest=d; u=p.u+t*(q.u-p.u); v=p.v+t*(q.v-p.v);
                        }
                    }
                }
                if (!inside && closest>radius2) continue;
            }
            float coverage = mask(u,v);
            if constexpr (Cards) {
                // Preserve the original clump's mask rank across neighboring
                // draws. Also test the actual support for an off-triangle center.
                if (!inside) coverage=std::min(coverage,mask(center_u,center_v));
            }
            if (!(coverage > 0.f) || Field(h,24) > coverage) continue;
            const float shape_rank = Field(shape,0);
            // Most blades are shorter; a small, stable minority reach higher.
            const float height = shape_rank < .86f ? 4.5f + 9.f * shape_rank :
                                                        12.24f + 9.76f * ((shape_rank - .86f) / .14f);
            if constexpr (Cards) {
                // Negative width tags an upright cutout in the shared grass batch.
                emit(Instance{{x, wa*a.y + wb*b.y + wc*c.y - 0.08f, z},
                    22.f, // Same maximum height as the near ribbons.
                    -card_width,
                    0.f,6.283185f * Field(shape,16),uncut ? card_fill : -card_fill});
                continue;
            }
            emit(Instance{{x, wa*a.y + wb*b.y + wc*c.y - 0.08f, z},
                height, 0.65f + 0.7f * Field(shape,8),
                6.283185f * Field(h,16), 6.283185f * Field(shape,16), Field(shape,24)});
        }
    }
}

} // namespace OOT3D::GrassBlades
