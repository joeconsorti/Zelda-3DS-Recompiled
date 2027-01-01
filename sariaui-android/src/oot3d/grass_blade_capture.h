// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <limits>
#include <map>
#include <numeric>
#include <new>
#include <stdexcept>
#include <tuple>
#include <vector>
#include "oot3d/grass_root_order.h"
#include "oot3d/interpolation_math.h"

namespace OOT3D::GrassBlades {
using Interpolation::Math::Matrix;

// Construct the upright billboard's tangent in the horizontal camera plane.
// Clip X can contain lens shift/shear along the view ray; using it directly
// can rotate the card toward edge-on. Clip W is constant across the tangent,
// so both edges stay at the same eye depth, even with a shifted replay lens.
inline std::array<float,2> CardRight(const Matrix& world_to_clip) {
    const auto& x=world_to_clip[0];
    const auto& w=world_to_clip[3];
    const double forward=std::hypot(w[0],w[2]);
    if (std::isfinite(forward) && forward>1e-8) {
        double tx=w[2]/forward,tz=-w[0]/forward;
        if (x[0]*tx+x[2]*tz<0.) {tx=-tx;tz=-tz;}
        return {float(tx),float(tz)};
    }
    // Orthographic views or a camera looking straight down have no usable
    // horizontal W gradient; use their projected screen X instead.
    const double right=std::hypot(x[0],x[2]);
    if (std::isfinite(right) && right>1e-8)
        return {float(x[0]/right),float(x[2]/right)};
    return {1.f,0.f};
}

inline std::optional<Matrix> InverseClip(Matrix m) {
    auto out = Interpolation::Math::Identity();
    for (unsigned c=0;c<4;++c) {
        unsigned pivot=c;
        for (unsigned r=c+1;r<4;++r) if (std::abs(m[r][c])>std::abs(m[pivot][c])) pivot=r;
        if (!std::isfinite(m[pivot][c]) || std::abs(m[pivot][c])<1e-10) return {};
        std::swap(m[c],m[pivot]); std::swap(out[c],out[pivot]);
        const auto d=m[c][c];
        for (unsigned j=0;j<4;++j) {m[c][j]/=d;out[c][j]/=d;}
        for (unsigned r=0;r<4;++r) if (r!=c) {
            const auto q=m[r][c];
            for (unsigned j=0;j<4;++j) {m[r][j]-=m[c][j]*q;out[r][j]-=out[c][j]*q;}
        }
    }
    return out;
}

inline std::optional<Vertex> DecodeWorld(const Matrix& clip_to_world, std::array<float,4> clip,
                                        float u, float v) {
    std::array<double,4> world{};
    for (unsigned r=0;r<4;++r)
        for (unsigned c=0;c<4;++c) world[r]+=clip_to_world[r][c]*clip[c];
    // The matched terrain shader has affine world positions: reject unusual
    // homogenous outputs rather than inventing a root near the camera.
    if (!std::isfinite(world[3]) || std::abs(world[3]-1.)>.04) return {};
    for (unsigned r=0;r<3;++r)
        if (!std::isfinite(world[r]) || std::abs(world[r])>1000000.) return {};
    if (!std::isfinite(u) || !std::isfinite(v)) return {};
    return Vertex{float(world[0]/world[3]),float(world[1]/world[3]),float(world[2]/world[3]),u,v};
}

inline std::optional<unsigned> Texel(float uv, unsigned size, unsigned wrap) {
    if (!std::isfinite(uv) || !size) return {};
    if (wrap==4 || wrap==5) wrap=uv<0 ? 2 : wrap-4;
    if (wrap==1 && (uv<0 || uv>=1)) return {};
    if (wrap==2 || wrap==6 || wrap==7) uv-=std::floor(uv);
    if (wrap==3) {
        uv-=2.f*std::floor(uv*.5f);
        if (uv>1) uv=2-uv;
    }
    return std::min(unsigned(std::clamp(uv,0.f,1.f)*size),size-1);
}

// Track which texture units contribute to the final PICA combiner color.
inline unsigned ContributingTextureMask(const auto& stages,unsigned buffer_rgb_mask,
                                 unsigned buffer_alpha_mask,unsigned enabled) {
    unsigned rgb=0,alpha=0,buffer_rgb=0,buffer_alpha=0,next_rgb=0,next_alpha=0;
    const auto source=[&](unsigned id,bool a) {
        if (id>=3 && id<=6) return enabled&(1u<<(id-3));
        if (id==0xd) return a?buffer_alpha:buffer_rgb;
        if (id==0xf) return a?alpha:rgb;
        return 0u;
    };
    const auto operands=[](unsigned op){return op==0?1u:(op==4 || op==8 || op==9)?3u:2u;};
    for(unsigned i=0;i<stages.size();++i) {
        const auto& stage=stages[i];
        unsigned color=0,next_a=0;
        for(unsigned j=0;j<operands(stage.ops_raw&15u);++j) {
            const auto mod=(stage.modifiers_raw>>(4*j))&15u;
            color|=source((stage.sources_raw>>(4*j))&15u,mod==2 || mod==3);
        }
        for(unsigned j=0;j<operands((stage.ops_raw>>16)&15u);++j) {
            const auto mod=(stage.modifiers_raw>>(12+4*j))&7u;
            next_a|=source((stage.sources_raw>>(16+4*j))&15u,mod<=1);
        }
        rgb=color;alpha=((stage.ops_raw&15u)==7)?color:next_a;
        buffer_rgb=next_rgb;buffer_alpha=next_alpha;
        if (buffer_rgb_mask&(1u<<i)) next_rgb=rgb;
        if (buffer_alpha_mask&(1u<<i)) next_alpha=alpha;
    }
    return rgb;
}

struct MaterialMatch {
    std::uint64_t hash;
    unsigned unit;
    unsigned coordinates;
    unsigned ground_material = 0;
};

inline std::optional<MaterialMatch> SelectGrassMaterial(unsigned used, bool texture2_use_coord1,
                                                        auto&& inspect) {
    // Unit 3 is procedural. Only the three image mappers have a terrain texture to inspect.
    for (unsigned unit = 0; unit < 3; ++unit) {
        if (!(used & (1u << unit))) continue;
        if (const auto hash = inspect(unit)) {
            const unsigned coordinates = unit == 2 && texture2_use_coord1 ? 1 : unit;
            return MaterialMatch{*hash, unit, coordinates};
        }
    }
    return {};
}

inline const auto& MaterialUV(const auto& vertex, unsigned coordinates) {
    if (coordinates == 0) return vertex.tc0;
    if (coordinates == 1) return vertex.tc1;
    return vertex.tc2;
}

// Vulkan's software path receives the same shader outputs as the accelerated
// path, expanded to triangles and converted from guest float24 to float32.
template<class V>
std::optional<Triangle> DecodeTerrainTriangle(const Matrix& clip_to_world, unsigned coordinates,
                                              const V& a, const V& b, const V& c) {
    const auto position = [&](const V& vertex) -> std::optional<Vertex> {
        if constexpr (requires { vertex.position; }) {
            const auto& p = vertex.position;
            const auto& uv = coordinates == 0 ? vertex.tex_coord0 :
                             coordinates == 1 ? vertex.tex_coord1 : vertex.tex_coord2;
            return DecodeWorld(clip_to_world, {p[0], p[1], p[2], p[3]}, uv[0], uv[1]);
        } else {
            const auto& p = vertex.pos;
            const auto& uv = MaterialUV(vertex, coordinates);
            return DecodeWorld(clip_to_world, {p.x.ToFloat32(), p.y.ToFloat32(),
                p.z.ToFloat32(), p.w.ToFloat32()}, uv.x.ToFloat32(), uv.y.ToFloat32());
        }
    };
    const auto p = position(a), q = position(b), r = position(c);
    if (p && q && r) return Triangle{*p, *q, *r};
    return {};
}

template<class V>
void AppendTerrainTriangle(std::vector<Triangle>& out, const Matrix& clip_to_world,
                           unsigned coordinates, const V& a, const V& b, const V& c) {
    if (auto triangle = DecodeTerrainTriangle(clip_to_world, coordinates, a, b, c))
        out.push_back(*triangle);
}

// Test the actual rendered triangle at Link's X/Z rather than ranking textures
// by how often they appeared elsewhere on screen during a report.
inline bool Underfoot(const Triangle& triangle, const std::array<float,3>& player) {
    const auto& [a,b,c] = triangle;
    const float area = Edge(a,b,c.x,c.z);
    if (std::abs(area) < .01f) return false;
    const float nx = (b.z-a.z)*(c.y-a.y) - (b.y-a.y)*(c.z-a.z);
    const float nz = (b.y-a.y)*(c.x-a.x) - (b.x-a.x)*(c.y-a.y);
    if (std::hypot(nx,nz) > .9f * std::abs(area)) return false;
    const auto [x,y,z] = player;
    const float wa = Edge(b,c,x,z)/area, wb = Edge(c,a,x,z)/area, wc = Edge(a,b,x,z)/area;
    if (wa < 0.f || wb < 0.f || wc < 0.f) return false;
    return std::abs(y - (wa*a.y + wb*b.y + wc*c.y)) <= 4.f;
}

template<class Vertices, class Visit>
bool VisitSoftwareTerrain(const Vertices& batch, Visit&& visit) {
    if (batch.empty() || batch.size() % 3 != 0) return false;
    for (std::size_t i = 0; i < batch.size(); i += 3)
        visit(batch[i], batch[i + 1], batch[i + 2]);
    return true;
}

struct TerrainBatch {
    std::uint32_t offset, count;
    bool operator==(const TerrainBatch&) const = default;
};
constexpr std::uint64_t ExpandedTerrainVertices(std::uint32_t source_count, bool strip_or_fan) {
    return strip_or_fan && source_count >= 3 ? 3ull * (source_count - 2) : 3ull * (source_count / 3);
}
inline std::optional<TerrainBatch> TerrainBatchRange(std::uint64_t full, std::uint64_t emitted,
                                                     std::size_t vertices) {
    if (!vertices || vertices % 3 || emitted % 3 || emitted < vertices ||
        emitted > full || emitted > UINT32_MAX) return {};
    return TerrainBatch{std::uint32_t(emitted - vertices), std::uint32_t(vertices)};
}

// The CPU vertex loader accepts 8- and little-endian 16-bit index streams.
inline std::pair<std::uint32_t,std::uint32_t> TerrainIndexRange(std::span<const std::uint8_t> indices,
                                                               bool wide) {
    std::uint32_t first = UINT32_MAX, last = 0;
    const unsigned stride = wide ? 2 : 1;
    for (std::size_t i = 0; i + stride <= indices.size(); i += stride) {
        const std::uint32_t id = wide ? (indices[i] | (std::uint32_t(indices[i+1]) << 8)) : indices[i];
        first = std::min(first,id);
        last = std::max(last,id);
    }
    return {first,last};
}
using Center = std::array<float,2>;
inline float Distance(float x,float z,Center center) {return std::hypot(x-center[0],z-center[1]);}

struct RootBounds {
    std::array<float,3> min{},max{};
    void Include(const Instance& root,bool first) {
        for (unsigned axis=0;axis<3;++axis) {
            min[axis]=first?root.base[axis]:std::min(min[axis],root.base[axis]);
            max[axis]=first?root.base[axis]:std::max(max[axis],root.base[axis]);
        }
    }
};

enum class TileVisibility { Outside, Partial, Inside };

// Clip terrain to the real view before visiting lattice cells. This culls
// only invisible geometry, without changing the world's spacing or roots.
struct FullView {
    Matrix transform{};
    float clip_x{1.f},clip_y{1.f};
    static constexpr unsigned EyePlane=6, PlaneCount=7;
    std::array<double,PlaneCount> blade_guard{};
    std::array<std::array<double,3>,PlaneCount> plane_axis{};

    explicit FullView(Matrix transform_,float x=1.f,float y=1.f,bool cards=false)
        :transform(transform_),clip_x(x),clip_y(y) {
        // Cover the tallest blade, including its maximum wind bend and
        // crossed-ribbon width, when only the tip falls inside the viewport.
        // The card guard includes its full half-width and maximum wind bend
        // for both the native frame and replay.
        const auto extent=cards?std::array{43.,50.,43.}:std::array{9.,23.,9.};
        for (unsigned axis=0;axis<3;++axis) {
            std::array<double,4> axis_clip{};
            for (unsigned r=0;r<4;++r) axis_clip[r]=transform[r][axis];
            axis_clip[0]*=clip_x;axis_clip[1]*=clip_y;
            for (unsigned plane=0;plane<blade_guard.size();++plane) {
                plane_axis[plane][axis]=std::abs(Plane(axis_clip,plane));
                if (plane!=EyePlane) blade_guard[plane]+=extent[axis]*plane_axis[plane][axis];
            }
        }
    }

    std::array<double,4> Clip(double x,double y,double z) const {
        std::array<double,4> p{};
        for (unsigned r=0;r<4;++r)
            p[r]=transform[r][0]*x+transform[r][1]*y+transform[r][2]*z+transform[r][3];
        p[0]*=clip_x;p[1]*=clip_y;
        return p;
    }
    static double Plane(const std::array<double,4>& p,unsigned plane) {
        // A small geometric guard preserves blade silhouettes and midpoint
        // motion at the edge. Actual final clipping remains Vulkan's job.
        constexpr double margin=1.06;
        switch (plane) {
        case 0:return p[3]*margin+p[0];
        case 1:return p[3]*margin-p[0];
        case 2:return p[3]*margin+p[1];
        case 3:return p[3]*margin-p[1];
        case 4:return -p[2]+p[3]*.02;
        case 5:return p[3]*margin+p[2];
        default:return p[3]; // Strict eye plane: no silhouette guard behind camera.
        }
    }
    double Distance(const std::array<double,4>& p,unsigned plane) const {
        return Plane(p,plane)+blade_guard[plane];
    }

    bool Visible(const Instance& root) const {
        const auto p=Clip(root.base[0],root.base[1],root.base[2]);
        if (!(p[3]>0.)) return false;
        for (unsigned plane=0;plane<EyePlane;++plane)
            if (!(Distance(p,plane)>=0.)) return false;
        return true;
    }

    TileVisibility Classify(const RootBounds& bounds) const {
        // Each guarded homogeneous plane is linear in world coordinates, so
        // its extrema over these cached roots lie inside the box intervals.
        // Leave numerical ties to the original per-root check.
        std::array<double,3> center{},extent{};
        double scale=1.;
        for (unsigned a=0;a<3;++a) {
            center[a]=std::midpoint(double(bounds.min[a]),double(bounds.max[a]));
            extent[a]=(double(bounds.max[a])-bounds.min[a])*.5;
        }
        const auto p=Clip(center[0],center[1],center[2]);
        for (unsigned r=0;r<4;++r) {
            const double clip_scale=r==0?std::abs(clip_x):r==1?std::abs(clip_y):1.;
            scale+=clip_scale*std::abs(transform[r][3]);
            for (unsigned a=0;a<3;++a)
                scale+=clip_scale*std::abs(transform[r][a])*(std::abs(center[a])+extent[a]);
        }
        // Bound cancellation and reassociation in evaluating the clip planes.
        constexpr double ulps=64.*std::numeric_limits<double>::epsilon();
        bool inside=true;
        for (unsigned plane=0;plane<blade_guard.size();++plane) {
            const auto& a=plane_axis[plane];
            const double span=a[0]*extent[0]+a[1]*extent[1]+a[2]*extent[2];
            const double value=Distance(p,plane);
            const double tolerance=(scale+blade_guard[plane]+span)*ulps;
            if (!std::isfinite(value) || !std::isfinite(span) || !std::isfinite(tolerance))
                return TileVisibility::Partial;
            if (value+span<-tolerance) return TileVisibility::Outside;
            inside&=value-span>tolerance;
        }
        return inside?TileVisibility::Inside:TileVisibility::Partial;
    }

    std::optional<ScanBounds> Bounds(const Triangle& triangle) const {
        struct Point {double x,z;std::array<double,4> clip;};
        std::array<Point,12> in{},out{};
        unsigned n=3;
        for (unsigned i=0;i<3;++i)
            in[i]={triangle[i].x,triangle[i].z,Clip(triangle[i].x,triangle[i].y,triangle[i].z)};
        for (unsigned plane=0;plane<PlaneCount;++plane) {
            if (!n) return {};
            unsigned count=0;
            auto a=in[n-1];
            auto da=Distance(a.clip,plane);
            for (unsigned i=0;i<n;++i) {
                const auto& b=in[i];const auto db=Distance(b.clip,plane);
                if (!std::isfinite(da) || !std::isfinite(db)) return {};
                if ((da>=0.)!=(db>=0.)) {
                    const auto t=da/(da-db);
                    Point p{std::lerp(a.x,b.x,t),std::lerp(a.z,b.z,t),{}};
                    for (unsigned k=0;k<4;++k) p.clip[k]=std::lerp(a.clip[k],b.clip[k],t);
                    out[count++]=p;
                }
                if (db>=0.) out[count++]=b;
                a=b;da=db;
            }
            n=count;std::swap(in,out);
        }
        if (!n) return {};
        ScanBounds b{float(in[0].x),float(in[0].z),float(in[0].x),float(in[0].z)};
        for (unsigned i=1;i<n;++i) {
            b.left=std::min(b.left,float(in[i].x));
            b.right=std::max(b.right,float(in[i].x));
            b.front=std::min(b.front,float(in[i].z));
            b.back=std::max(b.back,float(in[i].z));
        }
        return b;
    }
};

inline Center Anchor(const Matrix& camera,const std::optional<std::array<float,3>>& player,
                     Settings settings={}) {
    // This only moves the range cutoff; both modes use FullView to cull.
    if (settings.camera_distance) return {float(camera[0][3]),float(camera[2][3])};
    if (player) return {(*player)[0],(*player)[2]};
    // Keep compatible cutscene coverage when the gameplay camera cannot
    // provide a verified Link sample.
    return {float(camera[0][3]-120.*camera[0][2]),float(camera[2][3]-120.*camera[2][2])};
}

// Both tiers share this band. Moving the anchor changes which whole leaves
// are visible, never the size, pose or location of a surviving leaf.
inline float TransitionBand(float radius) {
    return std::clamp(radius*.05f,12.f,90.f);
}
inline float RangeWeight(const Instance& root,Center center,Settings settings) {
    if (settings.full_terrain) return 1.f;
    const float radius=settings.Range(),dx=root.base[0]-center[0],dz=root.base[2]-center[1];
    const auto d2=dx*dx+dz*dz;
    if (d2>=radius*radius) return 0.f;
    const float band=TransitionBand(radius);
    const float end=radius-band;
    if (d2<=end*end) return 1.f;
    const float t=(radius-std::sqrt(d2))/band;
    return t*t*(3.f-2.f*t);
}

// Terrain and the depthless HUD may use different register state. The
// renderer must still independently verify that the native color/depth
// surface it actually binds is the captured world framebuffer. Missing
// optional replay-camera metadata cannot invalidate native grass.
// The verified fairy glow is the first native translucent foreground
// layer, not a terrain draw. It must blend over already drawn grass.
constexpr bool GrassForegroundBoundary(bool depthless,bool orthographic,bool fairy) {
    return depthless && (orthographic || fairy);
}

constexpr bool MatchesWorldDepth(std::uint32_t world,std::uint32_t current,bool uses_depth) {
    return world && (!uses_depth || !current || world==current);
}

struct DrawPlan {
    bool native{};
    bool incomplete_replay{};
};
inline DrawPlan PlanDraw(bool has_roots, std::uint32_t world_depth,
                         std::uint32_t boundary_depth, bool requested_replay,
                         bool replay_slots_complete,bool boundary_uses_depth=true) {
    const bool native=has_roots && MatchesWorldDepth(world_depth,boundary_depth,boundary_uses_depth);
    return {native, native && requested_replay && !replay_slots_complete};
}

class PlacementCache {
public:
    struct Key {
        std::uint64_t geometry{},material{};
        auto operator<=>(const Key&) const=default;
    };
    static constexpr float Tile=96.f;
    void Begin(std::uint64_t frame,unsigned scene,unsigned generation,unsigned owner,Center center={},
               Settings settings={}) {
        if (scene!=scene_ || generation!=generation_ || owner!=owner_ ||
            settings.density!=settings_.density) {
            entries_.clear();
            order_ = {};
            roots_.clear();
            failed_=false;
            scene_=scene;generation_=generation;owner_=owner;
        } else if (settings.CardDensity()!=settings_.CardDensity() ||
                   CardGrid(settings)!=CardGrid(settings_)) {
            // A far-card override must not recapture geometry or repopulate near blades.
            for (auto& [key,entry]:entries_) entry.cards.clear();
        }
        if (frame!=frame_) {
            frame_=frame;roots_.clear();failed_=false;
            Prune();
        }
        center_=center;settings_=settings;
    }

    template<class Capture,class Mask>
    bool Add(Key key,const FullView& view,Capture&& capture,Mask&& mask,bool include_replay=true) {
        if (failed_) return false;
        const auto before=roots_.size();
        try {
            auto [it,fresh]=entries_.try_emplace(key);
            auto& entry=it->second;
            if (!fresh && entry.seen==frame_) return true;
            if (fresh && !capture(entry.triangles)) {entries_.erase(it);return false;}
            std::optional<FullView> prior,midpoint;
            if (include_replay && entry.view && frame_>entry.seen && frame_-entry.seen==1 &&
                (entry.view->transform!=view.transform || entry.view->clip_x!=view.clip_x ||
                 entry.view->clip_y!=view.clip_y)) {
                prior=entry.view;
                Matrix blended{};
                for (unsigned r=0;r<4;++r) for (unsigned c=0;c<4;++c)
                    blended[r][c]=std::midpoint(prior->transform[r][c],view.transform[r][c]);
                midpoint.emplace(blended,std::midpoint(prior->clip_x,view.clip_x),
                    std::midpoint(prior->clip_y,view.clip_y));
            }
            entry.seen=frame_;entry.view=view;
            const bool full=settings_.full_terrain;
            const float radius=settings_.Range();
            const float fade_inner=radius-TransitionBand(radius);
            const float fade_inner_sq=fade_inner*fade_inner;
            const float grid=settings_.Spacing();
            std::array<std::optional<FullView>,3> card_views{};
            if (!full && radius < settings_.CardRange()) {
                card_views[0].emplace(view.transform,view.clip_x,view.clip_y,true);
                if (prior) card_views[1].emplace(prior->transform,prior->clip_x,prior->clip_y,true);
                if (midpoint) card_views[2].emplace(midpoint->transform,midpoint->clip_x,
                                                    midpoint->clip_y,true);
            }
            for (std::size_t i=0;i<entry.triangles.size();++i) {
                const auto& triangle=entry.triangles[i];
                auto bounds=view.Bounds(triangle);
                const auto merge_bounds=[&](const auto& camera) {
                    if (!camera) return;
                    const auto other=camera->Bounds(triangle);
                    if (!other) return;
                    if (!bounds) {bounds=other;return;}
                    bounds->left=std::min(bounds->left,other->left);
                    bounds->front=std::min(bounds->front,other->front);
                    bounds->right=std::max(bounds->right,other->right);
                    bounds->back=std::max(bounds->back,other->back);
                };
                merge_bounds(prior);merge_bounds(midpoint);
                if (card_views[0] && !AddCards(entry,i,triangle,card_views,mask)) {
                    entry.seen=~std::uint64_t{0};
                    roots_.resize(before);
                    return false;
                }
                if (!bounds) continue;
                if (!settings_.full_terrain) {
                    bounds->left=std::max(bounds->left,center_[0]-radius);
                    bounds->right=std::min(bounds->right,center_[0]+radius);
                    bounds->front=std::max(bounds->front,center_[1]-radius);
                    bounds->back=std::min(bounds->back,center_[1]+radius);
                }
                if (!(bounds->left<bounds->right && bounds->front<bounds->back)) continue;
                for (int z=TileOf(bounds->front);z<=TileOf(bounds->back);++z) {
                    for (int x=TileOf(bounds->left);x<=TileOf(bounds->right);++x) {
                        const ScanBounds cell{Tile*x,Tile*z,Tile*(x+1),Tile*(z+1)};
                        if (!settings_.full_terrain && !OverlapsDisk(cell,center_,radius)) continue;
                        auto [page,build]=entry.tiles.try_emplace({i,x,z});
                        auto& tile=page->second;
                        tile.seen=frame_;
                        if (build) {
                            // An unavailable material does not install a
                            // partially or falsely empty tile.
                            const auto mapped=mask();
                            if (!mapped) {
                                entry.tiles.erase(page);
                                entry.seen=~std::uint64_t{0};
                                roots_.resize(before);
                                return false;
                            }
                            PlaceEach(triangle,cell,grid,*mapped,[&](const Instance& root) {
                                tile.bounds.Include(root,tile.roots.empty());
                                tile.roots.push_back(root);
                            });
                        }
                        if (tile.roots.empty()) continue;
                        const std::array<const FullView*,3> views{&view,prior?&*prior:nullptr,
                            midpoint?&*midpoint:nullptr};
                        std::array<const FullView*,3> partial{};
                        unsigned partial_count=0;
                        bool inside=false;
                        for (const auto* v:views) {
                            if (!v) continue;
                            const auto classification=v->Classify(tile.bounds);
                            if (classification==TileVisibility::Inside) {inside=true;break;}
                            if (classification==TileVisibility::Partial) partial[partial_count++]=v;
                        }
                        if (!inside && !partial_count) continue;
                        const auto& b=tile.bounds;
                        const bool unfaded=full || [&] {
                            const float dx=std::max(std::abs(b.min[0]-center_[0]),std::abs(b.max[0]-center_[0]));
                            const float dz=std::max(std::abs(b.min[2]-center_[1]),std::abs(b.max[2]-center_[1]));
                            return dx*dx+dz*dz<=fade_inner_sq;
                        }();
                        if (inside && unfaded) {
                            roots_.insert(roots_.end(),tile.roots.begin(),tile.roots.end());
                            continue;
                        }
                        for (const auto& root:tile.roots) {
                            if (!inside && !std::any_of(partial.begin(),partial.begin()+partial_count,
                                [&](const auto* v){return v->Visible(root);})) continue;
                            if (!unfaded) {
                                // The phase is a stable, uniformly distributed byte,
                                // independent of blade dimensions. Use bin midpoints
                                // so zero and full coverage always give empty/full.
                                const float rank=(root.phase*(255.f/6.283185f)+.5f)/256.f;
                                if (rank>=RangeWeight(root,center_,settings_)) continue;
                            }
                            roots_.push_back(root);
                        }
                    }
                }
            }
            return true;
        } catch (const std::bad_alloc&) {
            Fail();
        } catch (const std::length_error&) {
            Fail();
        }
        return false;
    }

    bool HasBlades() const {return !failed_ && !roots_.empty();}
    std::span<const Instance> FinishDraw(std::size_t capacity) {
        if (failed_) return {};
        if (roots_.size()<=capacity && order_.Distinct(roots_)) return roots_;
        return Finish();
    }
    std::span<const Instance> Finish() {
        if (failed_) return {};
        order_.SortUnique(roots_);
        return roots_;
    }

private:
    static constexpr float CardTile=384.f;
    static float CardGrid(Settings s) {
        // A camera-facing leaf presents more projected area than one crossed
        // ribbon root. This spacing matches the two tiers at equal percentages.
        return 7.4f*Grid/std::sqrt(3.f*s.CardDensity()/100.f);
    }
    template<class Mask>
    bool AddCards(auto& entry,std::size_t index,const Triangle& triangle,
                  const std::array<std::optional<FullView>,3>& views,Mask& mask) {
        // This tier is the lightweight horizon, not an extension of the
        // expensive blade-distance setting. Never scan the full scene at blade density.
        const float near=settings_.Range(), outer=settings_.CardRange();
        const float start=near-TransitionBand(near);
        if (outer<=near) return true;
        std::optional<ScanBounds> bounds;
        for (const auto& v:views) if (v) if (const auto b=v->Bounds(triangle)) {
            if (!bounds) bounds=b;
            else {
                bounds->left=std::min(bounds->left,b->left);bounds->front=std::min(bounds->front,b->front);
                bounds->right=std::max(bounds->right,b->right);bounds->back=std::max(bounds->back,b->back);
            }
        }
        if (!bounds) return true;
        const auto cell_of=[](float x){return int(std::floor(x/CardTile));};
        const float lo_x=std::max(bounds->left-MaxCardHalfWidth,center_[0]-outer);
        const float lo_z=std::max(bounds->front-MaxCardHalfWidth,center_[1]-outer);
        const float hi_x=std::min(bounds->right+MaxCardHalfWidth,center_[0]+outer);
        const float hi_z=std::min(bounds->back+MaxCardHalfWidth,center_[1]+outer);
        if (!(lo_x<hi_x && lo_z<hi_z)) return true;
        const auto axis=CardAxis::From(CardRight(views[0]->transform));
        const CardGround ground{triangle,axis};
        const float plane=axis.WithSlope(ground.gradient);
        const auto smoother=[](float t) {
            t=std::clamp(t,0.f,1.f);return t*t*(3.f-2.f*t);
        };
        const float tail=std::max(outer*.17f,near);
        const float fade_start=std::max(near,outer-tail);
        for (int z=cell_of(lo_z);z<=cell_of(hi_z);++z)
            for (int x=cell_of(lo_x);x<=cell_of(hi_x);++x) {
                const ScanBounds cell{CardTile*x,CardTile*z,CardTile*(x+1),CardTile*(z+1)};
                if (!OverlapsDisk(cell,center_,outer)) continue;
                const float dx=std::max(std::abs(cell.left-center_[0]),std::abs(cell.right-center_[0]));
                const float dz=std::max(std::abs(cell.front-center_[1]),std::abs(cell.back-center_[1]));
                if (dx*dx+dz*dz<=start*start) continue;
                auto [page,build]=entry.cards.try_emplace({index,x,z});
                auto& tile=page->second;
                tile.seen=frame_;
                if (build) {
                    const auto mapped=mask();
                    if (!mapped) {entry.cards.erase(page);return false;}
                    PlaceEach<true>(triangle,cell,CardGrid(settings_),*mapped,[&](const Instance& card){
                        tile.bounds.Include(card,tile.roots.empty());tile.roots.push_back(card);
                    },settings_.CardDensity());
                }
                if (tile.roots.empty()) continue;
                bool inside=false;
                std::array<const FullView*,3> partial{};
                unsigned n=0;
                for (const auto& v:views) if (v) {
                    const auto visibility=v->Classify(tile.bounds);
                    if (visibility==TileVisibility::Inside) {inside=true;break;}
                    if (visibility==TileVisibility::Partial) partial[n++]=&*v;
                }
                if (!inside && !n) continue;
                for (auto card:tile.roots) {
                    const float dist=Distance(card.base[0],card.base[2],center_);
                    if (dist<=start || dist>=outer) continue;
                    if (!inside && !std::any_of(partial.begin(),partial.begin()+n,
                        [&](const auto* v){return v->Visible(card);})) continue;
                    // A positive cached shade denotes a full disk on this
                    // triangle. Only edge candidates require a line clip.
                    if (card.shade>0.f) card.shade=float(4095<<12);
                    else {
                        const auto span=ground.Span(card);
                        if (!span) continue;
                        card.shade=*span;
                    }
                    card.height=plane;
                    card.angle=smoother((dist-start)/(near-start))*
                        (1.f-smoother((dist-fade_start)/(outer-fade_start)));
                    if (card.angle>0.f) roots_.push_back(card);
                }
            }
        return true;
    }
    void Prune() {
        // These are cache residency policies, not candidate or upload quotas.
        // A page absent from the cache is generated in full in Add().
        for (auto it=entries_.begin();it!=entries_.end();) {
            auto& entry=it->second;
            const auto old=[&](std::uint64_t age) {return frame_>age && frame_-age>2;};
            if (old(entry.seen)) {it=entries_.erase(it);continue;}
            const auto stale=[&](const auto& page){return old(page.second.seen);};
            std::erase_if(entry.tiles,stale);
            std::erase_if(entry.cards,stale);
            ++it;
        }
    }
    static int TileOf(float x) {return int(std::floor(x/Tile));}
    static bool OverlapsDisk(ScanBounds b,Center c,float radius) {
        const float dx=c[0]-std::clamp(c[0],b.left,b.right);
        const float dz=c[1]-std::clamp(c[1],b.front,b.back);
        return dx*dx+dz*dz<radius*radius;
    }
    void Fail() {roots_.clear();entries_.clear();failed_=true;}
    struct TileKey {std::size_t triangle;int x,z;auto operator<=>(const TileKey&)const=default;};
    struct TileData {std::vector<Instance> roots;RootBounds bounds;std::uint64_t seen{};};
    struct Entry {
        std::uint64_t seen=~std::uint64_t{0};
        std::vector<Triangle> triangles;
        std::optional<FullView> view;
        std::map<TileKey,TileData> tiles,cards;
    };
    std::map<Key,Entry> entries_;
    std::vector<Instance> roots_;
    RootOrder order_;
    std::uint64_t frame_=~std::uint64_t{0};
    unsigned scene_=~0u,generation_=~0u,owner_=~0u;
    Center center_{};
    Settings settings_{};
    bool failed_{};
};
} // namespace OOT3D::GrassBlades
