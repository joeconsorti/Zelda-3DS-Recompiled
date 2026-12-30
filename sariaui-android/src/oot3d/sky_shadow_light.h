// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace OOT3D::SkyShadowLight {
using Word = std::uint32_t;
using Direction = std::array<float,3>;

constexpr bool Outdoor(Word scene) {
    // The overworld scene range includes the enclosed Zora's Domain, the
    // crater's authored lighting and Goron City. Preserve those and interiors.
    const auto id=scene&0xffff;
    return id>=0x51 && id<=0x64 && id!=0x58 && id!=0x61 && id!=0x62;
}

// USA Rev 1. The reference shadow pass enumerates this native light list:
// node+0 holds LightInfo, node+8 holds the next node. LightInfo type 1 has
// three signed direction bytes at +4 and RGB at +7. Room point lights and
// camera-space GPU registers are deliberately not sources for the world sun.
template<class M, class ValidPointer>
std::optional<Direction> Read(M& m,Word play,Word scene,ValidPointer valid) {
    if (!Outdoor(scene) || !valid(play,0xa74) || m.Read(play+0x104)!=scene ||
        m.Read(0x4594e4)!=0xe1d600bc || m.Read(0x4596a0)!=0x587958)
        return {};
    auto node=m.Read(play+0xa70);
    if (!node) return {};
    std::array<Word,64> visited{};
    Direction sum{};
    for (unsigned count=0;*node;++count) {
        if (count==visited.size() || !valid(*node,12) ||
            std::find(visited.begin(),visited.begin()+count,*node)!=visited.begin()+count)
            return {};
        visited[count]=*node;
        const auto light=m.Read(*node);
        node=m.Read(*node+8);
        if (!light || !node) return {};
        if (!valid(*light,12)) continue;
        const auto type=m.Read(*light);
        if (!type || (*type&255)!=1) continue;
        const auto xyzr=m.Read(*light+4), gb=m.Read(*light+8);
        if (!xyzr || !gb) continue;
        const auto signed_byte=[](Word value) {
            return float(std::bit_cast<std::int8_t>(std::uint8_t(value)));
        };
        auto x=signed_byte(*xyzr), y=signed_byte(*xyzr>>8), z=signed_byte(*xyzr>>16);
        const float power=float((*xyzr>>24)+(*gb&255)+((*gb>>8)&255));
        const float length=std::hypot(x,y,z);
        if (!(y>0.f && power>0.f && length>=1.f)) continue;
        x/=length; y/=length; z/=length;
        // Keep near-horizon shadows within the retained map footprint. Blend
        // only upward world lights so opposing dawn/dusk sources pass through
        // overhead instead of flipping the sign of the shadow map's depth.
        const float weight=power*y;
        if (y<.71f) {
            const float scale=std::sqrt((1.f-.71f*.71f)/(1.f-y*y));
            x*=scale; z*=scale; y=.71f;
        }
        sum[0]+=weight*x; sum[1]+=weight*y; sum[2]+=weight*z;
    }
    if (!(sum[1]>0.f)) return {};
    return Direction{sum[0]/sum[1],1.f,sum[2]/sum[1]};
}

struct Tracker {
    std::optional<Direction> projected;
    Direction filtered{};
    std::int64_t last{};
    Word owner{},scene{},epoch{};

    void Reset() { *this={}; }
    bool ShouldSample(Word next_owner,Word next_scene,Word next_epoch,std::int64_t now) const {
        return owner!=next_owner || scene!=next_scene || epoch!=next_epoch ||
            !last || now<last || now-last>=20'000;
    }
    void Observe(std::optional<Direction> candidate,Word next_owner,Word next_scene,
                 Word next_epoch,std::int64_t now) {
        const bool new_context=owner!=next_owner || scene!=next_scene || epoch!=next_epoch || now<last;
        if (new_context) {
            Reset(); owner=next_owner; scene=next_scene; epoch=next_epoch;
        }
        if (!new_context && last && now-last<20'000) return;
        last=now;
        // Missing list on a guest transition isn't a new sun angle. Never
        // jump to fixed light until the world context actually changes.
        if (!candidate) return;
        if (!projected) {
            filtered=*candidate;
            projected=filtered;
            return;
        }
        for (const unsigned i:{0u,2u}) {
            const auto delta=(*candidate)[i]-filtered[i];
            filtered[i]+=std::clamp(.14f*delta,-.022f,.022f);
        }
        // Leave the exact same projection attached to both maps until there
        // is enough movement to justify regenerating and uploading them.
        if (std::max(std::abs(filtered[0]-(*projected)[0]),
                     std::abs(filtered[2]-(*projected)[2]))>=.011f)
            projected=filtered;
    }
};
} // namespace OOT3D::SkyShadowLight
