// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../frame.hpp"
#include "mist_terrain.hpp"
#include "../materials.hpp"
#include "../../offline/assets.hpp"
#include "oot3d/grass_blade_material.h"
#include "oot3d/grass_ground_material.h"
#include <unordered_map>
#include "oot3d/grass_blade_capture.h"
#include "oot3d/grass_blade_vk_shader.h"
namespace saria::port {
namespace Blades=OOT3D::GrassBlades;
// Rev 1 base mips. Map the prepared FNV keys to Saria's authored rules.
// The original native hash uses a different FNV seed. No runtime decoding.
struct Meadow : Blades::PortTopology {
    struct Source {
        const char* key;
        U rule,ground;
        bool maze{};
        bool mixed{},shore{},opening{};
        // The ride and the chase reuse one floor mesh at different scales.
        // Split the local scales from the columns of view * model before
        // taking a rigid inverse. Snap to the authored units so camera motion
        // and interpolated poses cannot jitter or re-key the placement grid.
        using Units=std::array<float,3>;
        Units terrainUnits(OOT3D::Interpolation::Math::Matrix& model)const{
            constexpr Units identity{1,1,1};
            if(!opening)return identity;
            constexpr Units ride{.1f,.1f,.1f},chase{.075f,.1f,.3f};
            auto matches=[&](const Units& scale){
                for(unsigned c=0;c<3;++c){
                    double norm=0;
                    for(unsigned r=0;r<3;++r)norm+=model[r][c]*model[r][c];
                    double expected=double(scale[c])*scale[c];
                    if(!(std::abs(norm-expected)<.01*expected))return false;
                }
                return true;
            };
            const Units scale=matches(ride)?ride:matches(chase)?chase:identity;
            if(scale!=identity){
                for(unsigned c=0;c<3;++c){
                    const double inverse=scale[c]==.1f?10.:1./scale[c];
                    for(unsigned r=0;r<3;++r)model[r][c]*=inverse;
                }
            }
            return scale;
        }
        bool usesTerrainTint()const{return key==nullptr;}
        float coverage(float u,float v,const unsigned char* rgb)const{
            namespace Rules=OOT3D::GrassBladeMaterial;
            // op_yuka_01 is shaded moss mixed with brown leaf litter.
            // A strict green cutoff leaves only isolated bright flecks.
            // Fade out over the brown twigs and deep crevices instead.
            if(opening){
                const float moss=std::clamp((rgb[1]-rgb[0]+27.f)/32.f,0.f,1.f);
                return moss*std::min(1.f,rgb[1]/32.f);
            }
            // MM's blended trail mips use a brighter green channel on dirt
            // than in shaded turf. Gate the existing density curve by hue.
            if(mixed && (rgb[1]<=rgb[0]+3 || rgb[1]<=rgb[2]))return 0.f;
            // spot04_02kabe_01r packs two 128x128 quadrants from the
            // village floor into its lower half. The top is wall and wood.
            if(maze){
                if(v<.5f)return 0;
                if(u>=.5f)v-=.5f;
            }
            return ground?Rules::GroundCoverage(ground,u,v,rgb[0],rgb[1],rgb[2]):
                Rules::Rules[rule-1].Coverage(u,v,rgb[0],rgb[1],rgb[2],rgb[3]);
        }
    };
    // Keep the original Plus horizon and density. At the automatic distance,
    // switch to its clump shader once a typical ribbon is about two pixels
    // wide. A manual distance always takes precedence.
    static Blades::Settings detail(Blades::Settings settings,U height){
        if(height && settings.automatic_distance && settings.distance==Blades::DefaultDistanceUnits && !settings.full_terrain){
            const auto far=int(settings.CardRange());
            settings.distance=std::clamp(int(height*7/8),Blades::MinDistanceUnits,settings.distance);
            settings.card_distance=far;
        }
        return settings;
    }
    using Root=Blades::Instance;
    struct Batch {float push[32]{}; U first,count,distant,cards,medium;};
    static_assert(sizeof(Root)==32);
    struct Patch {
        std::weak_ptr<const Geometry> owner;
        Blades::PlacementCache cache;
        float tint[3]{1.f,1.f,1.f};
        OOT3D::Interpolation::Math::Matrix transform{};
        Blades::Settings settings{};
        // Packed once per view, then copied contiguously on repeats.
        std::vector<Root> ribbons,distant,cards;
        U limit{},medium{};
        // Classify only on a fresh placement. Keep the high-curvature
        // blades fully sampled for longer and allow for camera reuse.
        void selectDetail(){
            medium=0;
            if(!settings.detailed)return;
            const auto& w=transform[3];
            auto split=std::partition(ribbons.begin(),ribbons.end(),[&](const Root& r){
                const auto& b=r.base;
                const float depth=w[0]*b[0]+w[1]*b[1]+w[2]*b[2]+w[3];
                const float seed=r.phase*2.351f;
                const float range=seed-std::floor(seed)>.45f?7.5f:4.5f;
                return depth*.96f<=r.height*range+float(travel);
            });
            medium=U(ribbons.end()-split);
        }
        bool clipped{};
        // A camera update in an earlier patch can move this patch's upload
        // offset without changing its view. Repack only when capacity binds.
        bool fits(U available) {
            if(limit==available)return true;
            if(clipped || ribbons.size()+distant.size()+cards.size()>available)return false;
            limit=available;
            uploaded=0;
            return true;
        }
        Wide uploaded{},placement{},fogPlacement{};
        U fogScene=~0u;
        bool ready{},provisional{};
        using Matrix=OOT3D::Interpolation::Math::Matrix;
        Matrix eye{},lens{};
        // Keep world-space roots resident across small changes in camera
        // pose. Always compare with the pose used for culling, never the
        // previous output, so a slow pan cannot outrun the guard band.
        static constexpr double travel=6.,turn=.018;
        bool covers(const Matrix& pose,const Matrix& projection)const{
            if(!ready || projection!=lens)return false;
            double delta=0,rotation=0;
            for(unsigned r=0;r<3;r++){
                double t=eye[r][3]-pose[r][3];
                delta+=t*t;
                for(unsigned c=0;c<3;c++){
                    double a=eye[r][c]-pose[r][c];
                    rotation+=a*a;
                }
            }
            return delta<=travel*travel && rotation<=2*turn*turn;
        }
        void filter(std::span<const Root> roots,bool shore=false){
            // Placement conservatively includes whole tiles. Reject individual
            // roots outside the side planes, with room for full wind and slope.
            float planes[4][4];
            for(unsigned i=0;i<4;i++){
                auto& plane=planes[i];
                for(unsigned j=0;j<4;j++)
                    plane[j]=transform[3][j]+((i&1)?1.f:-1.f)*transform[i/2][j];
                float len=std::sqrt(plane[0]*plane[0]+plane[1]*plane[1]+plane[2]*plane[2]);
                if(len>0)for(float& f:plane)f/=len;
            }
            ribbons.clear();distant.clear();cards.clear();
            for(const auto& r:roots){
                if(shore && r.base[1]<=0.f)continue;
                const bool card=r.width<0;
                const float half=card?11.f:r.height*.5f;
                const float radius=card?19.f-1.5f*r.width:1.21f*half+r.width;
                const auto& b=r.base;
                const auto& forward=transform[3];
                const float depth=forward[0]*b[0]+forward[1]*b[1]+forward[2]*b[2]+forward[3];
                if(depth<=-travel)continue;
                const float guard=radius+float(travel)+.04f*std::max(depth,0.f);
                bool visible=true;
                for(auto& q:planes){
                    if(q[0]*b[0]+q[1]*(b[1]+half)+q[2]*b[2]+q[3]<-guard){
                        visible=false;break;
                    }
                }
                if(!visible)continue;
                if(card)cards.push_back(r);
                // A reused view can move toward this root before reculling.
                // Switch topology only beyond the end of the GPU morph.
                else if(depth>r.height*13.f+guard-radius)distant.push_back(r);
                else ribbons.push_back(r);
            }
        }
    };
    Wide serial{};
    // Snow and swamp floors never generate grass. Check exact decoded mips
    // in the pinned Rev 1 scene, separately from the blade catalog.
    std::unordered_map<U,bool> fogFloors;
    std::unordered_map<U,Source> sources;
    using PatchKey=std::tuple<const Geometry*,U,U,U,U,Source::Units>;
    std::map<PatchKey,Patch> patches;
    std::vector<Batch> batches;
    // Patches live in stable map nodes until the next prepare().
    std::vector<Patch*> pending;
    void invalidateUploads(){
        for(auto& [key,patch]:patches)patch.uploaded=0;
    }
    U fairyWing{},fairyCore{},wingIndices=6;
    bool foreground(const Frame& frame,size_t i,size_t end)const{
        const auto& d=frame.draws[i];
        if(!d.params.projection[3][2])return false;
        if(fairyWing && d.params.texel==fairyWing && d.count==wingIndices)return true;
        if(!fairyCore || d.count!=4)return false;
        if(d.params.texel==fairyCore)return true;
        // The additive halo also occurs on unrelated lights. Match the
        // halo/core pair even on frames without any wing geometry.
        if((d.uiState&3)!=2 || i+1>=end)return false;
        const auto& next=frame.draws[i+1];
        return !next.screen && next.count==4 && next.params.texel==fairyCore;
    }
    void load(Assets assets){
        sources.clear();patches.clear();fogFloors.clear();
        fairyWing=fairyCore=0;wingIndices=6;
        if(assets.data && assets.bytes>=32 && !memcmp(assets.data,"MM10GPU1",8)){
#if defined(TERMINA_SESSION) && defined(__ANDROID__) && !__has_include("mm_meadow.inc")
#error "MM3D session requires the prepared meadow table"
#endif
#if __has_include("mm_meadow.inc")
            // The prepared MM pack uses byte offsets instead of asset paths.
            // Check the exact base mip once on binding, even if a stale
            // compiled catalog accompanies a repacked scene.
            struct Floor {U offset,w,h;Wide signature;bool snow;};
            static constexpr Floor floors[]={
                {102156792,128,128,0xe7ed16a23b8276cdull,true},
                {102242808,256,128,0xa21ab3097c335af1ull,true},
                {126587796,128,128,0x3808df7655a91b87ull,true},
                {132885912,128,128,0xe7ed16a23b8276cdull,true},
                {135584824,256,128,0x6f86240684f196c1ull,true},
                {148401556,128,128,0xde36946e63fc6ecfull,true},
                {150790952,128,128,0x89c3fa16f75225ceull,true},
                {153358708,128,128,0x6b462d419a344f87ull,true},
                {162809428,128,128,0x6b462d419a344f87ull,true},
                {165976668,128,128,0x13cb4c4148dff8ffull,false},
                {166062684,128,128,0x866eda4e2db1692dull,false},
                {309520704,128,128,0x80d85ff4a18fda83ull,true},
                {344892568,128,128,0xbe671a6184659697ull,false},
            };
            for(auto& t:floors){
                U bytes=4*t.w*t.h;
                if(Wide(t.offset)+bytes<=assets.bytes &&
                   hashMaterial(14695981039346656037ull,assets.data+t.offset,bytes)==t.signature)
                    fogFloors.emplace(preparedTexture|(t.offset/4),t.snow);
            }
            struct Plane {U offset,w,h;Wide signature;U rule;bool mixed,shore;};
            static constexpr Plane planes[]={
#include "mm_meadow.inc"
                {}
            };
            for(const auto& p:planes){
                if(!p.offset || p.rule>OOT3D::GrassBladeMaterial::Rules.size())continue;
                const U bytes=p.w*p.h*4;
                if(Wide(p.offset)+bytes>assets.bytes ||
                   hashMaterial(14695981039346656037ull,assets.data+p.offset,bytes)!=p.signature)continue;
                const U key=preparedTexture|(p.offset/4);
                if(!p.rule){fairyWing=key;wingIndices=24;continue;}
                const bool opening=p.signature==0xe2798ee658da4444ull;
                sources.emplace(key,Source{nullptr,p.rule,0,false,p.mixed,p.shore,opening});
                // Fog can gather over the bare path. Grass still requires live turf.
                if(opening)fogFloors.emplace(key,false);
            }
#endif
            return;
        }
        static constexpr Source catalog[]={
            {"@rgba/0000675a/128x128/5f1d88cb834e4fba",18,0},
            {"@rgba/0000675a/256x256/e1f53aa7d2e14431",30,0},
            {"@rgba/0000675a/256x256/83967b5c1199d9b2",32,0},
            {"@rgba/0000675a/128x256/b706dfe3d7c36f43",15,0},
            {"@rgba/0000675a/256x256/07e06da2bd8e64a2",31,0},
            {"@rgba/0000675a/128x128/ce718dc755d93893",17,0},
            {"@rgba/0000675a/128x128/2fb0ec4890e0a301",19,0},
            {"@rgba/0000675a/256x256/472edcc83f25f29c",13,0},
            {"@rgba/0000675a/256x128/bf8fb34a41149f58",5,0},
            {"@rgba/0000675a/128x256/0e4f5c35331091bc",16,0},
            {"@rgba/0000675a/256x256/b30659c2599eb99e",3,0},
            {"@rgba/0000675a/256x256/d0c95e41437a8965",4,0},
            {"@rgba/0000675a/256x256/99bf2ebb4f4f367a",20,1},
            {"@rgba/0000675a/256x128/f9cfbc00174e68c9",0,2},
            {"@rgba/0000675a/256x256/ad4bb810270c89ca",21,0},
            {"@rgba/0000675a/256x256/4db39546c94bebe7",28,0},
            {"@rgba/0000675a/256x256/dcec4d164ac9353b",27,3},
            {"@rgba/0000675a/128x64/586d971d36526afc",0,4},
            {"@rgba/0000675a/256x128/cabad37d41d2ea08",25,0},
            {"@rgba/0000675a/128x128/8d861d301e55bc8f",2,0},
            {"@rgba/0000675a/256x256/2fb9094f56acd026",1,0},
            {"@rgba/0000675a/256x256/030ca7e8df4a05e8",1,0,true},
            {"@rgba/0000675a/256x128/cc51c9c4231cb618",26,0},
            {"@rgba/0000675a/256x256/9adbae405ba00b02",10,0},
            {"@rgba/0000675a/256x128/de42ee1f757d796a",24,0},
            {"@rgba/0000675a/256x256/6a329a8469f634e7",23,0},
            {"@rgba/0000675a/256x256/ad8b1c04c326f5f5",11,0},
            {"@rgba/0000675a/256x256/782841d48f40e015",29,0},
            {"@rgba/0000675a/256x128/7e34ec12f80207c4",14,0},
            {"@rgba/0000675a/256x256/ace6fecae2a1524d",12,0},
            {"@rgba/0000675a/256x256/0ead7274877ff1e0",22,0},
            {"@rgba/0000675a/256x256/0f34e81fba4e13c1",9,0},
            {"@rgba/0000675a/256x256/5e3ddc840727532b",7,0},
            {"@rgba/0000675a/256x256/97d1a80706a25dff",8,0},
            {"@rgba/0000675a/128x128/ada4569b9b2e4a2f",6,0},
        };
        auto texture=[&](const char* key){
            Wide bytes{};
            auto* ptr=saria_asset(&assets,key,&bytes);
            return ptr?preparedTexture|U((ptr-assets.data)/4):0u;
        };
        fairyWing=texture("@rgba/14016757/32x64/626c2995cb7cb89e");
        fairyCore=texture("@rgba/14016758/32x32/0464689a7e43f9e3");
        for(auto source:catalog){
            if(U key=texture(source.key))sources.emplace(key,source);
        }
    }
    static float wrap(float x,U mode){
        if((mode&3)==0)return x-std::floor(x);
        if((mode&3)==1)return 1.f-std::abs(x-2.f*std::floor(.5f*x)-1.f);
        return std::clamp(x,0.f,1.f);
    }
    template<class Terrain=MistTerrain>
    void prepare(const Frame& frame,Assets assets,U capacity,bool contact,float scaleX,float scaleY,
                 size_t sceneEnd,U height=0,bool generated=false,Terrain* mist=nullptr){
        namespace Math=OOT3D::Interpolation::Math;
        if(!mist){
            batches.clear();pending.clear();
            std::erase_if(patches,[](const auto& item){return item.second.owner.expired();});
            ++serial;
        }
        auto settings=detail(Blades::GetSettings(),height);
        U used{};
        for(const auto& d:std::span(frame.draws).first(sceneEnd)){
            const auto& p=d.params;
            if(d.screen || !d.mesh || d.bones || !(p.flags&materialFlag) || p.projection[3][2]>=-.25f)continue;
            auto found=sources.find(p.texel);
            const auto floor=mist?fogFloors.find(p.texel):fogFloors.end();
            bool extra=floor!=fogFloors.end();
            if((found==sources.end() && !extra) || !p.width || !p.height)continue;
            if(Wide(p.width)*p.height+(p.texel&~preparedTexture)>assets.bytes/4)continue;
            const Source bare{};
            const auto& source=found==sources.end()?bare:found->second;
            const auto& mesh=frame.meshes[d.mesh-1];
            const auto* data=frame.pixels.data()+materialAt(p.flags);
            MaterialData::Layer layer;
            std::memcpy(&layer,data+layerStart,sizeof(layer));
            const auto* pixels=assets.data+4ull*(p.texel&~preparedTexture);
            auto mask=[&](float u,float v){
                float s=wrap(u,d.sampling>>8),f=1-wrap(v,d.sampling>>10);
                if(!(s>=0 && s<=1 && f>=0 && f<=1))return 0.f;
                U x=std::min(p.width-1,U(s*p.width)),y=std::min(p.height-1,U(f*p.height));
                auto rgb=pixels+4*(x+y*p.width);
                s=(x+.5f)/p.width;f=(y+.5f)/p.height;
                if(extra && rgb[3]>127 && (!floor->second || (rgb[0]>100 && rgb[2]>=rgb[0])))return 1.f;
                if(found==sources.end())return 0.f;
                return source.coverage(s,f,rgb);
            };
            // Undo the portrait screen rotation before the shared frustum test.
            auto model=Math::Identity(),projection=Math::Identity();
            for(unsigned r=0;r<4;r++)for(unsigned c=0;c<4;c++){
                if(r<3)model[r][c]=p.model[r][c];
                projection[r][c]=r<2?-p.projection[1-r][c]:p.projection[r][c];
            }
            for(auto& v:projection[0])v*=scaleX;
            for(auto& v:projection[1])v*=scaleY;
            // Apply the same final eye transform as the CMB vertex program.
            auto camera=Math::Identity();
            for(unsigned r=0;r<3;r++)for(unsigned c=0;c<4;c++)
                camera[r][c]=std::bit_cast<float>(data[cameraIndex+4*r+c]);
            model=Math::Multiply(camera,model);
            const auto units=source.terrainUnits(model);
            const PatchKey key{mesh.get(),d.first,d.firstIndex,d.count,p.texel,units};
            Patch scratch;
            auto& patch=mist?scratch:patches[key];
            patch.owner=mesh;
            using World=std::array<std::array<float,4>,3>;
            const World world=mist?mist->world(model):World{};
            if constexpr(requires(Terrain& t){t.material;})if(mist)mist->material=p.texel;
            auto capture=[&](std::vector<Blades::Triangle>& triangles){
                float sum[3]{};
                for(U i=0;i+2<d.count;i+=3){
                    Blades::Triangle tri{};
                    for(U j=0;j<3;j++){
                        U index=mesh->indices[d.firstIndex+i+j];
                        if(index>=d.vertexCount)return false;
                        const auto& v=mesh->vertices[d.first+index];
                        if(source.usesTerrainTint())for(U c=0;c<3;c++)sum[c]+=v.color[c];
                        auto uv=((layer.sampling>>16)&255)==1?v.uv1:v.uv;
                        auto coord=[&](const float* row){return row[0]*uv[0]+row[1]*uv[1]+row[3];};
                        tri[j]={units[0]*v.position[0],units[1]*v.position[1],units[2]*v.position[2],
                                coord(layer.matrix[0]),coord(layer.matrix[1])};
                    }
                    if(mist)mist->add(tri,world,mask,source.shore);
                    else triangles.push_back(tri);
                }
                // Treat half intensity as neutral in the terrain palette.
                // Cache it with the mesh. Time-of-day light stays dynamic.
                if(source.usesTerrainTint() && d.count)
                    for(U c=0;c<3;c++)patch.tint[c]=2.f*sum[c]/d.count;
                return true;
            };
            if(mist){
                std::vector<Blades::Triangle> unused;
                capture(unused);
                if constexpr(requires(Terrain& t,Patch& p){t.includeRoots(p,world,false);}){
                    auto it=patches.find(key);
                    if(it!=patches.end())mist->includeRoots(it->second,world,source.shore);
                }
                continue;
            }
            auto transform=Math::Multiply(projection,model);
            auto eye=Math::InverseRigid(model);
            float x=eye[0][3],z=eye[2][3];
            if(!(std::abs(x)<1e6f && std::abs(z)<1e6f))continue;
            auto& cache=patch.cache;
            // A fast pan can leave the guard band between two source poses.
            // The in-between view may recull for itself, but its distance
            // ranks must not become the next game frame's placement anchor.
            if((patch.provisional && !generated) || !patch.fits(capacity-used) ||
               patch.settings!=settings || !patch.covers(eye,projection)){
                patch.ready=false;patch.uploaded=0;
                // Age tiles only on placement updates. Counting reused frames
                // here would evict every tile before the next small pan.
                cache.Begin(++patch.placement,0,0,0,{x,z},settings);
                // Each interpolated output already has its own camera.
                // Plus also captures two other views for deferred replay.
                auto guarded=transform;
                guarded[3][3]+=Patch::travel;
                if(!cache.Add({Wide(d.firstIndex)<<32|d.count,p.texel},Blades::FullView(guarded,.96f,.96f),
                              capture,[&]{return std::optional{mask};},false))continue;
                patch.transform=transform;patch.eye=eye;patch.lens=projection;patch.settings=settings;
                const auto roots=cache.FinishDraw(capacity-used);
                patch.limit=capacity-used;
                patch.filter(roots,source.shore);
                // Offscreen tiles must not evict visible roots in a camera pan.
                patch.clipped=patch.ribbons.size()+patch.distant.size()+patch.cards.size()>patch.limit;
                size_t left=patch.limit;
                for(auto* group:{&patch.ribbons,&patch.distant,&patch.cards}){
                    if(group->size()>left)group->resize(left);
                    left-=group->size();
                }
                patch.provisional=generated;
                patch.selectDetail();
                patch.ready=true;
            }
            const U count=U(patch.ribbons.size()+patch.distant.size()+patch.cards.size());
            if(!count)continue;
            auto& batch=batches.emplace_back();
            batch.first=used;batch.count=count;
            auto push=batch.push;
            for(unsigned r=0;r<4;r++)for(unsigned c=0;c<4;c++)push[c*4+r]=transform[r][c];
            // Camera right in the horizontal plane, shared by all roots.
            const float length=std::hypot(push[0],push[8]);
            push[17]=length>1e-6f?push[0]/length:1.f;
            push[18]=length>1e-6f?push[8]/length:0.f;
            push[20]=push[21]=1;push[24]=settings.detailed?1.f:-1.f;push[27]=contact;
            if(U fog=data[fogIndex];fog && Wide(fog-1)+fogWords<=frame.pixels.size()){
                push[22]=fog-1;
                for(U i=0;i<3;i++)push[28+i]=((frame.pixels[fog-1]>>(8*i))&255)/255.f;
                push[31]=frame.pixels[fog];
            }
            if(source.usesTerrainTint()){
                // MM3D_RENDERER keeps the original fog in the atmosphere
                // buffer. The same colour applies to both blades and cards.
                for(U c=0;c<3;c++){
                    const float ambient=std::bit_cast<float>(data[lightsIndex+8+c]);
                    // A point source has no uniform contribution across a
                    // terrain patch. Sample the first directional row instead.
                    U row=lightsIndex;
                    while(row<lightsIndex+36 && std::bit_cast<float>(data[row+3])<0)row+=12;
                    const float diffuse=row<lightsIndex+36 && data[row+3]?
                        std::bit_cast<float>(data[row+4+c]):0.f;
                    const float light=data[lightsIndex+3]?ambient+.5f*diffuse:1.f;
                    push[28+c]=std::sqrt(std::clamp(patch.tint[c]*light,.04f,1.56f));
                }
            }
            batch.count=U(patch.ribbons.size());
            batch.medium=patch.medium;
            batch.distant=U(patch.distant.size());
            batch.cards=U(patch.cards.size());
            pending.push_back(&patch);
            used+=count;
            if(used==capacity)break;
        }
    }
    // Only this step touches GPU-visible memory. It must run after fence
    // completion and any buffer resize, even for a reused stationary view.
    void upload(unsigned char* output){
        for(size_t i=0;i<pending.size();++i){
            auto& patch=*pending[i];
            const auto& batch=batches[i];
            auto* dst=output+sizeof(Root)*batch.first;
            // limit pins this patch to the same byte offset. Only reuse
            // immediately consecutive resident ranges in the fenced arena.
            if(!patch.uploaded || patch.uploaded+1!=serial){
                if(batch.count)std::memcpy(dst,patch.ribbons.data(),sizeof(Root)*batch.count);
                dst+=sizeof(Root)*batch.count;
                if(batch.distant)std::memcpy(dst,patch.distant.data(),sizeof(Root)*batch.distant);
                dst+=sizeof(Root)*batch.distant;
                if(batch.cards)std::memcpy(dst,patch.cards.data(),sizeof(Root)*batch.cards);
            }
            patch.uploaded=serial;
        }
    }
};
}
