// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include "ground_mist.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>
namespace saria::port {
struct Vertex {
    float position[3],color[4],uv[2];
    uint8_t joints[4],weights[4];
    int8_t normal[4];
    float uv1[2];
    bool setNormal(const float* n){
        for(int i=0;i<3;++i){
            if(!std::isfinite(n[i]))return false;
            normal[i]=int8_t(std::lround(double(std::clamp(n[i],-1.f,1.f))*127));
        }
        normal[3]=0;
        return true;
    }
};
// Prebuilt scene pipeline choices. UI draws select their own topology.
enum SceneMode : U {Solid,Translucent,Additive,ColorAdd,Multiply,Overlay,SceneModes};
inline constexpr U samplerWrap(U s,U t){
    // SDK order is edge, border, repeat, mirror. Shader order is repeat,
    // mirror, edge, border, shared with CMB texture sampling.
    auto axis=[](U mode){return mode<4?(mode^2u):0u;};
    return (axis(s)<<8)|(axis(t)<<10);
}
inline constexpr U linearFilter=1u<<13;
inline constexpr U sampledImage=1u<<14;
// Scene flags encode the one-based palette word offset in bits 2..27.
// When lit, eleven vec4 records immediately precede the palette.
inline constexpr U litFlag=1u<<31, colorFlag=1u<<30, rigidLightFlag=1u<<29;
inline constexpr U materialFlag=1u<<28, paletteMask=(1u<<26)-1, lightWords=44;
// Material data precedes lighting and pose data in the same storage buffer.
// Keep all arrays word-aligned. Image locations are fixed up for each submit.
struct MaterialData {
    U program,alpha,fragment,blendAlpha;
    U colors[6],emission,specular;
    float view[3][4];
    struct Layer {
        U image,width,height,sampling;
        float matrix[3][4];
    } layers[3];
    float diffuse[4],ambient[4],lights[9][4];
    struct Mip { U image,words,levels,bias; } mips[3];
    U fog; // one-based word offset to the per-frame atmosphere table
    U formats[3];
    float camera[3][4]; // pose to eye space, separate from projector coordinates
};
static_assert(sizeof(MaterialData)==144*4);
static_assert(offsetof(MaterialData,formats)==129*sizeof(U)); // scene_formula mask formats
inline constexpr U cameraIndex=offsetof(MaterialData,camera)/4;
inline constexpr U viewIndex=offsetof(MaterialData,view)/4;
inline constexpr U lightsIndex=offsetof(MaterialData,lights)/4;
static_assert(cameraIndex==132 && viewIndex==12 && lightsIndex==80);
inline constexpr U materialWords=sizeof(MaterialData)/4;
inline constexpr U fogIndex=offsetof(MaterialData,fog)/4;
inline constexpr U fogWords=130;
inline constexpr U layerStart=offsetof(MaterialData,layers)/4;
inline constexpr U mipStart=offsetof(MaterialData,mips)/4;
inline constexpr U layerWords=sizeof(MaterialData::Layer)/4;
inline constexpr U materialAt(U flags){
    return ((flags>>2)&paletteMask)-1-((flags&litFlag)?lightWords:0)-materialWords;
}
// Non-indexed draws have no pose palette. Bits 3..27 hold the one-based
// address of a UI record, preserving list/strip and additive blend flags.
// UiData::lights normally names a one-based vertex-light block. A tagged
// offset instead indexes a zero-based fragment block (ambient + two lights).
// Program 12 can carry a predecoded single-texture equation in colors[3].
// Generic stage-update masks occupy only the low byte.
inline constexpr U directDiffuseTag=1u<<31;
inline constexpr U ootLightTag=1u<<30; // MM3D fragment record followed by a native MaterialData before UiData
inline constexpr U fragmentLightTag=1u<<31, fragmentLightWords=13;
struct UiData {
    U program,image,width,height;
    U colors[6],sampling;
    U fog,lights;
    float view[3][4];
};
static_assert(sizeof(UiData)==25*4);
inline constexpr U uiOffset(U flags){return flags&1?0u:flags>>3;}
// Bit 5 distinguishes source-colour addition from source-alpha addition.
// Low bits retain the additive category, depth mode and culling flag.
inline constexpr U sourceColorAdd=32u;
struct Draw {
    struct Constants {
        float projection[4][4],model[3][4];
        U texel,width,height,flags;
    } params;
    static constexpr U glyphRun=0x474c5950;
    static constexpr U pauseArt=0x50555345, pauseMap=0x504d4150;
    U first,count,screen,marker;
    // Mesh addressing is independent of the material program family.
    struct Stream {
        U vertex{},index{},texture{},terrain{};
        U pose{},matrices{}; // One-based MM pose palette in frame words.
        bool rigid{},actor{},opaque{},cover{};
    } stream{};
    // Pose palette offset is in 32-bit words relative to this model.
    U palette{},bones{};
    SceneMode mode{};
    // Low two bits select blending, next two depth, bit 4 back-face culling.
    U uiState{1u|(2u<<2)};
    float uiDepthBias{};
    // Low byte is the alpha test reference. Bits 8-11 encode wrap modes,
    // bit 12 selects a monochrome shadow mask, bit 13 linear filtering.
    // The Vulkan backend sets bit 14 only after image placement.
    U sampling{};
    // Scene indices are local to this draw's vertex range. UI uses a
    // linear vertex stream and leaves both fields zero.
    U firstIndex{},vertexCount{};
    // Zero selects the transient stream. Scene draws are relative to the
    // immutable mesh at this one-based slot in the submitted frame.
    U mesh{};
    // Fixed sampler state and a one-based snapshot slot per animated layer.
    struct Animation { U filter,bias,storage; } animation[3]{};
    U mipRecord{}; // One-based four-word record for a retained texture chain.
};
static_assert(sizeof(Draw::Constants)==128 && sizeof(Vertex)==56);
// The low bits address immutable, word-aligned RGBA data in the prepared
// pack. Unmarked offsets refer to this frame's transient buffer.
inline constexpr U preparedTexture=1u<<31;
// A pack has at most 2^30 32-bit words. Bit 30 selects a shared UI
// image by slot, leaving the untagged range for transient pixel offsets.
inline constexpr U atlasTexture=1u<<30;
using Atlas=std::vector<U>;
struct Geometry {
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
};
struct Frame : Geometry {
    GroundMist mist{};
    U generation{}; // Per mesh lifetime, independent of shared geometry and recycled handles.
    U sunClock=~0u,flarePoint=~0u;
    float sunFocus[3]{};
    float shadowStep[4]{};
    std::vector<std::shared_ptr<const Geometry>> meshes;
    size_t sharedVertices{},sharedIndices{};
    // Draws refer to one-based slots. Several instances of a tree or
    // character can use one slot while keeping distinct pose snapshots.
    U attachMesh(const std::shared_ptr<const Geometry>& g){
        auto it=std::find(meshes.begin(),meshes.end(),g);
        if(it!=meshes.end())return U(it-meshes.begin())+1;
        if(vertices.size()+sharedVertices+g->vertices.size()>1048576 ||
           indices.size()+sharedIndices+g->indices.size()>1048576)return 0;
        meshes.push_back(g);
        sharedVertices+=g->vertices.size();
        sharedIndices+=g->indices.size();
        return U(meshes.size());
    }
    // Only model handles keep mutable stream addresses. Render frames retain
    // immutable geometry snapshots, including across interpolated presents.
    struct LiveColor {U vertex,address;float scale;};
    std::vector<LiveColor> liveColors;
    std::vector<Draw> draws;
    std::vector<U> pixels;
    std::vector<std::shared_ptr<const Atlas>> atlases;
    size_t atlasWords{};
    // Optional font sheets must leave room for the remaining native menu
    // images and material data, even during transitions between pages.
    bool canScaleText(size_t words)const{
        return pixels.size()+atlasWords+words<=3*1024*1024;
    }
    bool attach(std::shared_ptr<const Atlas> image,U width,U height,U& texel){
        if(!image || image->empty() || image->size()!=size_t(width)*height)return false;
        auto it=std::find(atlases.begin(),atlases.end(),image);
        if(it!=atlases.end()){
            texel=atlasTexture|U(it-atlases.begin());
            return true;
        }
        if(pixels.size()+atlasWords+image->size()>4194304 || atlases.size()>=4096)return false;
        texel=atlasTexture|U(atlases.size());
        atlasWords+=image->size();
        atlases.push_back(std::move(image));
        return true;
    }
    bool attach(std::shared_ptr<const Atlas> image,Draw::Constants& params){
        return attach(std::move(image),params.width,params.height,params.texel);
    }
    struct Image {
        U source,width,height,offset,format;
        const char* compiledKey{};
        Wide content{};
    };
    std::vector<Image> images;
    // Snapshot SariaUI's live draw handles before handing the frame to
    // the render thread. The UI can recycle them when changing rooms.
    struct PauseLayers {
        U header{},shadow{},title{},background{},tabs{},icons{},text{},corner{},paper{};
        bool inventory{},dungeon{},customChart{};
    } pause{};
    U menuId{};
    bool menu{},title{};
    // Save the scene before orthographic overlays. A subsequent frame can
    // request a constant-alpha blend of that image after bloom.
    U clearDepthAt{~0u};
    bool saveScene{};
    // A depth-only menu submission replaces the HUD over the prior world.
    bool preserveScene{};
    float historyAlpha{};
    // Only the suffix after the stationary map frame and tabs is dynamic.
    // Texture handles refer to this submission's already attached tiles.
    struct MapLayer {
        size_t draw{},vertex{};
        std::array<U,4> tiles{};
        U texel{},language{};
        bool light{};
    } mapLayer{};
    void clear(){
        pause={};mapLayer={};menuId=0;menu=title=false;liveColors.clear();
        clearDepthAt=~0u;
        saveScene=preserveScene=false;historyAlpha=0;
        sunClock=flarePoint=~0u;mist={};shadowStep[3]=0;
        atlases.clear();atlasWords=0;
        meshes.clear();sharedVertices=sharedIndices=0;
        vertices.clear();indices.clear();draws.clear();pixels.clear();images.clear();
    }
};
}
