// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "oot3d/interpolation_math.h"
#include "oot3d/projected_ground_shadow.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace OOT3D::LinkModelShadow {
using Interpolation::Math::Matrix;
using Point = std::array<float, 3>;
using Triangle = std::array<Point, 3>;
using Rows = std::array<std::array<float, 4>, 3>;

constexpr float LightSlope = ProjectedGroundShadow::LightSlope; // world (1, 2, 1)

// A height-field projection uses height as its depth coordinate. Store the
// world horizontal displacement per unit of height, not a camera direction.
struct LightProjection {
    float x=LightSlope,z=LightSlope;
    friend constexpr bool operator==(const LightProjection&,const LightProjection&)=default;
};

inline std::optional<LightProjection> FromWorldLight(Point towards_light) {
    const auto [x,y,z]=towards_light;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !(y>0))
        return {};
    const double length=std::hypot(double(x),double(y),double(z));
    if (!(length>1e-6) || y/length<0.1)
        return {}; // At the horizon the height-field projection is singular.
    return LightProjection{float(double(x)/y),float(double(z)/y)};
}
inline LightProjection ProjectionFor(const std::optional<Point>& world_light) {
    return world_light ? FromWorldLight(*world_light).value_or(LightProjection{}) :
        LightProjection{};
}

constexpr float Radius = 40.f;
constexpr float SceneRadius = 320.f;
constexpr float SceneCell = 64.f;
constexpr float DistantSceneRadius = 960.f;
constexpr float DistantSceneCell = 256.f;
constexpr unsigned DistantSceneSize = 192;
constexpr unsigned MaxLinkMapSize = 640;
constexpr unsigned MaxSceneMapSize = 512;
constexpr unsigned MaxShadowStreamBytes = 4u*1024*1024;
constexpr unsigned DistantRasterWork = 650'000;
constexpr unsigned SceneRasterWork = 2'000'000;
constexpr unsigned StableSceneFrames = 4;
constexpr unsigned SceneGraceFrames = 8;
constexpr unsigned RecentStructureGraceFrames = 90;
constexpr unsigned LargeRoomCasterGraceFrames = 240;
constexpr unsigned StructureProofSpan = 12;
constexpr float StableLargeCasterSpan = 48.f;
constexpr float StableStructuralSpan = 28.f;
constexpr float StableStructuralRise = 16.f;
constexpr unsigned StableRoomFrames = 3;
constexpr unsigned SceneDecodeBudget = 12000;
constexpr unsigned StarvedRoomGraceFrames = 120;

// A verified receiver can lose large casters before they gather the normal
// sightings when CPU decode runs out. Absence in that case is not evidence of
// removal. Only carry this tentative geometry within the same room/target.
constexpr bool CarryStarvedRoomCaster(std::uint64_t frame,std::uint64_t last,bool large,
                                      bool verified_room,bool same_target,bool starved) {
    return starved && large && verified_room && same_target && frame>last &&
           frame-last<=StarvedRoomGraceFrames;
}

// Reserve a slice for late uncached draws while the previous draw pass was
// starved. Sweep the reserve boundary so the same ordering cannot exclude
// the same medium/large caster every frame. Existing exact hits cost zero.
constexpr unsigned DecodeAllowance(unsigned frame,unsigned seen,unsigned previous_seen,
                                  bool previously_starved) {
    if (!previously_starved || previous_seen<16 || (frame & 3)==0) return SceneDecodeBudget;
    const unsigned boundary=previous_seen*((frame & 3)+1)/5;
    return seen<=boundary ? SceneDecodeBudget*3/4 : SceneDecodeBudget;
}

inline bool SameWorldCaster(std::span<const Triangle> a,std::span<const Triangle> b) {
    if (a.empty() || a.size()!=b.size()) return false;
    // Enough for float24 reconstruction noise, well below a normal character
    // step. Keep the original world triangles; never average changed shapes.
    for (std::size_t i=0;i<a.size();++i)
        for (unsigned vertex=0;vertex<3;++vertex)
            for (unsigned axis=0;axis<3;++axis)
                if (!(std::abs(a[i][vertex][axis]-b[i][vertex][axis])<=0.20f)) return false;
    return true;
}

constexpr bool IsLargeRoomCaster(Point lo,Point hi) {
    const float x=hi[0]-lo[0], z=hi[1]-lo[1], h=hi[2]-lo[2];
    // Segmented walls, rails and roofs need not each span the whole building.
    // Compact shallow props still need the normal evidence and grace window.
    const float length=std::max(x,z), width=std::min(x,z);
    return length>=64.f || (length>=StableLargeCasterSpan && width>=24.f) ||
        (length>=StableStructuralSpan && width>=8.f && h>=StableStructuralRise);
}

constexpr unsigned RetentionFrames(bool verified_room,bool large,bool established=false) {
    if (!verified_room || !large) return SceneGraceFrames;
    return established ? LargeRoomCasterGraceFrames : RecentStructureGraceFrames;
}
constexpr bool StructureEstablished(unsigned sightings,std::uint64_t first,std::uint64_t latest) {
    return sightings>=StableSceneFrames && latest>=first && latest-first>=StructureProofSpan;
}
// Rank explicitly verified world depth above a provisional depth-only draw.
// Once verified, only a broader verified region can displace it. Do not let
// the last similarly sized draw switch the projection or framebuffer.
constexpr bool PreferWorldReceiver(bool previous_valid,bool candidate_valid,
                                   std::uint64_t previous_area,std::uint64_t candidate_area,
                                   bool same_target) {
    if (!candidate_area) return false;
    if (previous_valid!=candidate_valid) return candidate_valid;
    if (candidate_area!=previous_area) return candidate_area>previous_area;
    return !previous_valid && same_target;
}
constexpr bool UseRoomCaster(bool receiver_confirmed,bool verified_room,bool large) {
    return receiver_confirmed && verified_room && large;
}
// Accumulate stable sightings over a short draw-budget/culling gap. The
// caller retains only identical geometry on the same target and room.
constexpr unsigned NextSceneStability(unsigned sightings,std::uint64_t frame,std::uint64_t last,
                                      bool same_owner,unsigned grace=SceneGraceFrames) {
    if (!sightings || !same_owner || frame<=last || frame-last>grace)
        return 1;
    return std::min(sightings+1,StableSceneFrames);
}
// A guest draw source names a mesh buffer, not a world instance. Only a
// replacement occupying the same light-space footprint can evict a confirmed
// room structure. Four walls may share a model without sharing a shadow.
constexpr bool SameCasterFootprint(const Point& lo,const Point& hi,
                                  const Point& candidate_lo,const Point& candidate_hi) {
    constexpr float Tolerance=1.5f;
    for (unsigned axis=0;axis<3;++axis) {
        const float dl=candidate_lo[axis]-lo[axis], dh=candidate_hi[axis]-hi[axis];
        if (!(dl>=-Tolerance && dl<=Tolerance && dh>=-Tolerance && dh<=Tolerance))
            return false;
    }
    return true;
}

using VisibleCaster = std::pair<std::uint64_t,std::uint64_t>; // draw source, mesh key
template<class Lookup>
bool HasCasterReplacement(std::span<const VisibleCaster> visible,std::uint64_t source,
                          std::uint64_t key,const Point& lo,const Point& hi,
                          bool room_caster,Lookup&& lookup) {
    const auto first=std::lower_bound(visible.begin(),visible.end(),VisibleCaster{source,0});
    for (auto it=first;it!=visible.end() && it->first==source;++it) {
        if (!room_caster || it->second==key) return true;
        const auto& candidate=lookup(it->second);
        if (SameCasterFootprint(lo,hi,candidate.lower,candidate.upper)) return true;
    }
    return false;
}

constexpr bool RetainSceneCaster(std::uint64_t frame,std::uint64_t last,unsigned consecutive,
                                 bool replacement_visible,bool target_matches,
                                 bool verified_room=false,bool large=false,bool established=false) {
    const auto required=verified_room && large ? StableRoomFrames : StableSceneFrames;
    return target_matches && !replacement_visible && consecutive>=required &&
           frame>last && frame-last<=RetentionFrames(verified_room,large,established);
}
struct SceneUploadLayout {
    // Near/far offsets and occupied bounds, Link crop/floor, then the native
    // origin, two projection slopes and Link map side for grass receivers.
    static constexpr unsigned HeaderBytes=30*sizeof(float);
    unsigned link_bytes{},world_bytes{},world_offset{},stream_bytes{};
};
constexpr SceneUploadLayout UploadLayout(unsigned link_size,unsigned world_size,unsigned alignment,
                                          bool resident_world,unsigned distant_size=0,
                                          unsigned cropped_link_samples=0) {
    const unsigned full=link_size*link_size;
    const unsigned link=SceneUploadLayout::HeaderBytes+
        (cropped_link_samples?std::min(full,cropped_link_samples):full)*sizeof(float);
    const unsigned world=(world_size*world_size+distant_size*distant_size)*sizeof(float);
    alignment=std::max(1u,alignment);
    const unsigned offset=world && !resident_world ? (link+alignment-1)/alignment*alignment : 0;
    return {link,world,offset,offset ? offset+world : link};
}
struct SceneSlotFence {
    std::uint64_t tick{};
    bool deferred{};
    void Retire(std::uint64_t recorded_tick,bool replay_pending) {
        tick=recorded_tick;deferred=replay_pending;
    }
    void ReplayDrained(std::uint64_t recorded_tick) {
        if (deferred) Retire(recorded_tick,false);
    }
    bool Reusable(std::uint64_t gpu_tick) const {return !deferred && gpu_tick>=tick;}
};

inline Point SceneOrigin(Point p,unsigned size,LightProjection light={}) {
    for (auto& v : p) v=std::round(v/SceneCell)*SceneCell;
    // Quantize the coarse world cell onto a single world-light texel lattice.
    // A cell change can translate the map, but cannot resample a stationary edge.
    const double step=2.*SceneRadius/std::max(1u,size);
    for (const unsigned axis:{0u,2u}) {
        const double skew=double(axis==0?light.x:light.z)*p[1];
        p[axis]=float(std::round((p[axis]-skew)/step)*step+skew);
    }
    return p;
}
inline Point DistantOrigin(Point p,LightProjection light={}) {
    // Snap independently in light space. This guarantees that the whole
    // continuous receiver falloff is covered before and after recentering.
    constexpr double texel=2.*DistantSceneRadius/DistantSceneSize;
    const double y=std::round(p[1]/DistantSceneCell)*DistantSceneCell;
    for (const unsigned axis:{0u,2u}) {
        const double slope=axis==0?light.x:light.z;
        const double cell=std::round((p[axis]-slope*p[1])/DistantSceneCell)*DistantSceneCell;
        p[axis]=float(std::round(cell/texel)*texel+slope*y);
    }
    p[1]=float(y);
    return p;
}
constexpr unsigned SceneMapSize(int request, int quality) {
    // The 1024 preference controls the screen mask. Use a finer 384²
    // scenery map at that setting, without resizing the distant tier.
    return request>0 ? unsigned(std::clamp(int(std::int64_t(request)*3/8),128,int(MaxSceneMapSize))) :
        std::array{128u,384u,448u}[std::clamp(quality,0,2)];
}
constexpr float Empty = -10000.f;
constexpr unsigned MaxTriangles = 8192;

constexpr unsigned MapSize(int request, int quality) {
    // This is a local shadow map, not the former full-screen depth mask.
    if (request > 0) return unsigned(std::clamp(request / 2, 80, int(MaxLinkMapSize)));
    return std::array{96u, 384u, 512u}[std::clamp(quality, 0, 2)];
}

inline Point LightSpace(Point world, Point origin,LightProjection light={}) {
    const float h = world[1] - origin[1];
    return {world[0] - origin[0] - light.x*h,
            world[2] - origin[2] - light.z*h, h};
}

// Keep caster identity in world coordinates. A direction change only affects
// its projected bounds, never its identity or similarity to a retained mesh.
struct Bounds {
    Point lower,upper;
};
inline Bounds ProjectBounds(const Bounds& world,LightProjection light) {
    auto result=world;
    for (const unsigned axis:{0u,2u}) {
        const float shear=axis==0?light.x:light.z;
        const float a=-shear*world.lower[1], b=-shear*world.upper[1];
        result.lower[axis]+=std::min(a,b);
        result.upper[axis]+=std::max(a,b);
    }
    return {{result.lower[0],result.lower[2],result.lower[1]},
            {result.upper[0],result.upper[2],result.upper[1]}};
}

// Return the largest projected texel drift possible for the caster's vertical
// span. A cached map and its receiver must use the same accepted projection.
inline float LightDriftTexels(LightProjection resident,LightProjection next,
                             float max_height_from_anchor,float radius,unsigned size) {
    if (!(radius>0) || !size || !(max_height_from_anchor>=0))
        return std::numeric_limits<float>::infinity();
    return std::max(std::abs(resident.x-next.x),std::abs(resident.z-next.z))*
           max_height_from_anchor*(float(size)/(2.f*radius));
}

inline ProjectedGroundShadow::Plane ReprojectFloor(ProjectedGroundShadow::Plane p,
                                                    LightProjection to) {
    if (to==LightProjection{} || !(p[3]>0.f)) return p;
    const float denom=1.f-p[0]*(to.x-LightSlope)-p[1]*(to.z-LightSlope);
    if (!(denom>=0.4f)) return {};
    for (unsigned i=0;i<3;++i) p[i]/=denom;
    if (!(p[0]*p[0]+p[1]*p[1]<=4.f)) return {};
    return p;
}

// Screen inputs are (NDC.x * eye distance, NDC.y * eye distance,
// eye distance, 1). Recover the light-space receiver from its camera depth.
inline std::optional<Rows> Receiver(const Matrix& lens, const Matrix& eye_to_world,
                                    float clip_x, float clip_y, Point origin,LightProjection light={}) {
    if (!Interpolation::Math::Rigid(eye_to_world) ||
        !Interpolation::Math::Near(lens,lens,0) ||
        !(clip_x > 0 && std::abs(clip_y) > 0) ||
        lens[3][0] != 0 || lens[3][1] != 0 || lens[3][3] != 0 ||
        !(lens[3][2] < -0.25 && lens[3][2] >= -4)) return {};
    const double a=lens[0][0], b=lens[0][1], c=lens[1][0], d=lens[1][1];
    const double det=a*d-b*c, w=-lens[3][2];
    if (std::abs(det)<1e-6) return {};
    Matrix to_eye = Interpolation::Math::Identity();
    to_eye[0] = {d*w/(det*clip_x), -b*w/(det*clip_y),
                (d*lens[0][2]-b*lens[1][2])/det,
                (-d*lens[0][3]+b*lens[1][3])/det};
    to_eye[1] = {-c*w/(det*clip_x), a*w/(det*clip_y),
                (-c*lens[0][2]+a*lens[1][2])/det,
                (c*lens[0][3]-a*lens[1][3])/det};
    to_eye[2] = {0,0,-1,0};
    auto world = Interpolation::Math::Multiply(eye_to_world,to_eye);
    for (unsigned i=0;i<3;++i) world[i][3]-=origin[i];
    Rows rows{};
    for (unsigned j=0;j<4;++j) {
        rows[0][j]=float(world[0][j]-light.x*world[1][j]);
        rows[1][j]=float(world[2][j]-light.z*world[1][j]);
        rows[2][j]=float(world[1][j]);
    }
    for (const auto& row:rows)
        for (float n:row)
            if (!std::isfinite(n)) return {};
    return rows;
}

// Convert the receiver from normalized attachment coordinates to this draw's
// NDC, including rotated/cropped render targets and scaled framebuffers.
inline std::optional<Rows> ForAttachment(Rows rows, std::array<float,4> viewport,
                                         unsigned width, unsigned height) {
    const auto [x,y,w,h]=viewport;
    if (!width || !height || !(w>=1 && h>=1) ||
        !std::all_of(viewport.begin(),viewport.end(),[](float v) {return std::isfinite(v);}))
        return {};
    for (auto& row:rows) {
        row[2]-=row[0]*(1.f+2.f*x/w)+row[1]*(1.f+2.f*y/h);
        row[0]*=2.f*width/w;
        row[1]*=2.f*height/h;
    }
    return rows;
}

struct Map {
    Point origin{};
    LightProjection light{};
    unsigned size{};
    std::vector<float> samples;
    unsigned triangles{};
    bool failed{};
    float radius=Radius;
    unsigned work_left{},triangle_limit=MaxTriangles;
    bool limited{},uncapped{};
    std::array<unsigned,4> occupied{}; // inclusive min/max texels, in light space

    std::array<float,4> SampleBounds() const {
        if (!Ready()) return {};
        return {float(occupied[0])-1.f,float(occupied[1])-1.f,
                float(occupied[2])+1.f,float(occupied[3])+1.f};
    }

    // Exact rectangle containing every texel ever written since Begin.
    // The Link pass uses conservative triangle bounds instead of tracking
    // every pixel. An empty map never exposes stale texels to the shader.
    struct Crop {
        unsigned x{}, y{}, width{}, height{};
        unsigned Area() const {return width*height;}
    };
    Crop OccupiedCrop() const {
        const auto [x0,y0,x1,y1]=occupied;
        if (x0>=size || y0>=size || x1>=size || y1>=size || x1<x0 || y1<y0) return {};
        return {x0,y0,x1-x0+1,y1-y0+1};
    }
    void CopyCrop(void* dst,Crop crop) const {
        if (!crop.Area()) return;
        if (crop.width==size) {
            std::memcpy(dst,samples.data()+std::size_t(crop.y)*size,crop.Area()*sizeof(float));
            return;
        }
        const auto row_bytes=std::size_t(crop.width)*sizeof(float);
        for (unsigned row=0;row<crop.height;++row)
            std::memcpy(static_cast<char*>(dst)+row*row_bytes,
                samples.data()+std::size_t(crop.y+row)*size+crop.x,row_bytes);
    }
    void Begin(Point center,unsigned dim,float half_extent=Radius,LightProjection projection={},
               bool uncap_scenery=false) {
        origin=center;light=projection;
        const unsigned cap=half_extent==Radius?MaxLinkMapSize:
            (half_extent==DistantSceneRadius?DistantSceneSize:MaxSceneMapSize);
        const unsigned next_size=std::min(dim,cap);
        if (next_size!=size || samples.size()!=std::size_t(next_size)*next_size)
            samples.assign(std::size_t(next_size)*next_size,Empty);
        else {
            const auto clear=OccupiedCrop();
            if (clear.Area()>samples.size()/2) std::fill(samples.begin(),samples.end(),Empty);
            else for (unsigned row=0;row<clear.height;++row)
                std::fill_n(samples.data()+std::size_t(clear.y+row)*size+clear.x,clear.width,Empty);
        }
        size=next_size; triangles=0; failed=false;
        radius=half_extent;
        uncapped=uncap_scenery && radius!=Radius;
        work_left=radius==Radius ? UINT32_MAX :
            (radius==DistantSceneRadius ? DistantRasterWork :
             SceneRasterWork+std::min(2'000'000u, (std::max(size,256u)-256u)*8'000u));
        triangle_limit=radius==Radius ? MaxTriangles : 48000;
        limited=false;
        occupied={size,size,0,0};
    }

    bool Ready() const {return !failed && triangles && !samples.empty();}

    template<bool TightenRows=true> void Add(const Triangle& triangle) {
        if (failed || limited || !size) return;
        Triangle projected{};
        for (unsigned i=0;i<3;++i) {
            projected[i]=LightSpace(triangle[i],origin,light);
            // The palette can also be reused to draw a preview/cutscene model.
            // Reject wildly displaced vertices rather than shadow the wrong draw.
            for (const auto v:projected[i])
                if (!std::isfinite(v) || std::abs(v)>(radius==Radius ? 115.f : 65536.f)) return;
            for (unsigned axis=0;axis<2;++axis)
                projected[i][axis]=(projected[i][axis]/(2*radius)+.5f)*size;
        }
        auto [a,b,c]=projected;
        const auto cross=[](const Point& p, const Point& q, float x, float y) {
            return (q[0]-p[0])*(y-p[1])-(q[1]-p[1])*(x-p[0]);
        };
        const float area=cross(a,b,c[0],c[1]);
        if (std::abs(area)<1e-5f) return;
        const auto first=[&](unsigned ax){return std::max(0,int(std::ceil(std::min({a[ax],b[ax],c[ax]})-.5f)));};
        const auto last=[&](unsigned ax){return std::min(int(size)-1,int(std::floor(std::max({a[ax],b[ax],c[ax]})-.5f)));};
        const int x0=first(0), x1=last(0), y0=first(1), y1=last(1);
        if (x0>x1 || y0>y1) return;
        if (!uncapped && triangles>=triangle_limit) {
            if (radius==Radius) failed=true;
            else limited=true;
            return;
        }
        const unsigned work=unsigned(x1-x0+1)*unsigned(y1-y0+1);
        if (!uncapped && work>work_left) {
            // One oversized receiver polygon must not discard every later
            // compact caster. Preserve the strict cumulative fill limit.
            if (work_left<1024) limited=true;
            return;
        }
        if (!uncapped) work_left-=work;
        ++triangles;
        const float inv=1.f/area;
        const float du=(b[1]-c[1])*inv, dv=(c[1]-a[1])*inv;
        bool hit=false;
        const auto cover=[&](int left,int right,int y) {
            occupied[0]=std::min(occupied[0],unsigned(left));
            occupied[1]=std::min(occupied[1],unsigned(y));
            occupied[2]=std::max(occupied[2],unsigned(right));
            occupied[3]=std::max(occupied[3],unsigned(y));
        };
        const bool track=radius!=Radius;
        const bool scanline=TightenRows && radius!=Radius && x1-x0>=18 &&
            std::abs(area)<float(work)*.52f;
        const float dt=-du-dv;
        const auto reciprocal=[](float d) {return std::abs(d)>1e-8f ? 1.f/d : 0.f;};
        const float ru=reciprocal(du),rv=reciprocal(dv),rt=reciprocal(dt);
        for (int y=y0;y<=y1;++y) {
            const float py=y+.5f;
            float u=cross(b,c,x0+.5f,py)*inv;
            float v=cross(c,a,x0+.5f,py)*inv;
            int begin=x0,end=x1;
            if (scanline) {
                // Solve each affine barycentric edge for its row interval.
                // Keep a pixel of slack and retain the exact coverage test
                // so work drops for long slivers without widening the shadow.
                const auto tighten=[&](float value,float slope,float inv_slope) {
                    if (!inv_slope) return;
                    const float cross_at=-(value+1e-5f)*inv_slope;
                    if (!std::isfinite(cross_at)) return;
                    const auto bound=std::clamp(cross_at,-2.f,float(x1-x0)+2.f);
                    if (slope>0) begin=std::max(begin,x0+int(std::floor(bound))-1);
                    else end=std::min(end,x0+int(std::ceil(bound))+1);
                };
                tighten(u,du,ru);tighten(v,dv,rv);tighten(1-u-v,dt,rt);
                if (begin>end) continue;
                const auto covered=[&](int x) {
                    const float a=u+du*(x-x0), b=v+dv*(x-x0);
                    return a>=-1e-5f && b>=-1e-5f && 1-a-b>=-1e-5f;
                };
                while (begin<=end && !covered(begin)) ++begin;
                while (end>=begin && !covered(end)) --end;
                if (begin>end) continue;
                u+=du*(begin-x0);v+=dv*(begin-x0);
                float height=u*a[2]+v*b[2]+(1-u-v)*c[2];
                const float step=du*(a[2]-c[2])+dv*(b[2]-c[2]);
                auto* dst=samples.data()+std::size_t(y)*size+begin;
                for (int x=begin; x<=end; ++x, ++dst, height+=step) *dst=std::max(*dst,height);
                cover(begin,end,y);
                hit=true;
                continue;
            }
            auto* dst=samples.data()+std::size_t(y)*size+begin;
            int first_hit=end+1,last_hit=begin-1;
            for (int x=begin;x<=end;++x,u+=du,v+=dv,++dst) {
                const float t=1-u-v;
                if (u >= -1e-5f && v >= -1e-5f && t >= -1e-5f) {
                    *dst=std::max(*dst,u*a[2]+v*b[2]+t*c[2]);
                    if (track) {first_hit=std::min(first_hit,x);last_hit=x;}
                    hit=true;
                }
            }
            if (track && first_hit<=last_hit) cover(first_hit,last_hit,y);
        }
        if (!hit) --triangles;
        else if (!track) {cover(x0,x1,y0);cover(x0,x1,y1);}
    }
};
} // namespace OOT3D::LinkModelShadow
