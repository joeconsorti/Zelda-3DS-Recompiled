// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include "ground_mist.hpp"
#include <algorithm>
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
inline constexpr U cameraIndex=offsetof(MaterialData,camera)/4;
inline constexpr U viewIndex=offsetof(MaterialData,view)/4;
inline constexpr U lightsIndex=offsetof(MaterialData,lights)/4;
static_assert(cameraIndex==132 && viewIndex==12 && lightsIndex==80);
inline constexpr U materialWords=sizeof(MaterialData)/4;
inline constexpr U fogIndex=offsetof(MaterialData,fog)/4;
inline constexpr U fogWords=130;
static_assert(offsetof(MaterialData,formats)==129*sizeof(U)); // CMB10 mask inputs
inline constexpr U layerStart=offsetof(MaterialData,layers)/4;
inline constexpr U mipStart=offsetof(MaterialData,mips)/4;
inline constexpr U layerWords=sizeof(MaterialData::Layer)/4;
inline constexpr U materialAt(U flags){
    return ((flags>>2)&paletteMask)-1-((flags&litFlag)?lightWords:0)-materialWords;
}
// Non-indexed draws have no pose palette. Bits 3..27 hold the one-based
// address of a UI record, preserving list/strip and additive blend flags.
struct UiData {
    U program,image,width,height;
    U colors[6],sampling;
    U fog,lights;
    float view[3][4];
};
static_assert(sizeof(UiData)==25*4);
inline constexpr U uiOffset(U flags){return flags&1?0u:flags>>3;}
struct Draw {
    struct Constants {
        float projection[4][4],model[3][4];
        U texel,width,height,flags;
    } params;
    U first,count,screen,marker;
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
    bool glowRequested=true;
    // Upper display only, packed as RRGGBB00. Zero retains the black clear.
    U upperClear{};
    U sunClock=~0u;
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
    // Allow one supersampled inventory plate alongside the existing HD
    // fonts. Native texture decoding keeps its independent 4M-word cap.
    static constexpr U snapshotCapacity=6*1024*1024;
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
        if(pixels.size()+atlasWords+image->size()>snapshotCapacity || atlases.size()>=4096)return false;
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
    bool samplesHistory(const Draw& d)const{
        const U offset=uiOffset(d.params.flags);
        return !d.screen && offset && Wide(offset)+9<pixels.size() && (pixels[offset+9]&0x8000u);
    }
    // Full-resolution monochrome combiner after the half-resolution
    // feedback quad. This texture aliases the live color attachment.
    // Keep the native tint and fade constants for the final GPU resolve.
    const U* memoryFilter(size_t i)const{
        if(!i || i>=draws.size())return nullptr;
        const auto& d=draws[i];
        const U off=uiOffset(d.params.flags);
        if(d.screen || d.count!=4 || d.params.width!=512 || d.params.height!=512 ||
           !off || Wide(off)+9>=pixels.size() || !samplesHistory(draws[i-1]) ||
           Wide(d.first)+4>vertices.size())return nullptr;
        const auto* ui=pixels.data()+off-1;
        // Pinned Rev 1 material program, DOT3 grayscale and color interpolation.
        if(ui[0]!=0x463 || ui[4]!=0x80808080 || ui[5]!=0x808ecaa6)return nullptr;
        const auto* v=vertices.data()+d.first;
        float x=0,y=0;
        for(int k=1;k<4;k++){
            x=std::max(x,std::abs(v[k].position[0]-v[0].position[0]));
            y=std::max(y,std::abs(v[k].position[1]-v[0].position[1]));
        }
        return x==400 && y==240?ui+4:nullptr;
    }
    bool samplesHistory()const{
        return std::any_of(draws.begin(),draws.end(),[&](const Draw& d){return samplesHistory(d);});
    }
    // The interactive sheet follows the preview draws in a unified menu.
    // No game memory or serialized Draw layout depends on this presentation.
    float offerOffset{};
    U panelFrom=~0u;
#ifdef TERMINA_SESSION
    // Set by the compiled display boundary, before any presentation queue.
    bool mainFinished{};
    bool singleScreenReady()const{
        if(!mainFinished || (pausePage && pausePage!=dekPage))return false;
        if(dekPage>GiveMask && dekPage!=FilePrompt)return false;
        if(panelFrom!=~0u && (panelFrom || !dekPage))return false;
        return std::none_of(draws.begin(),draws.end(),[](const Draw& d){return d.screen!=0;});
    }
#endif
    // Only the game thread can consume these. No display, camera, or
    // secondary surface can be built from this small HUD input list.
    struct HudInput {
        std::vector<Draw> sprites;
        Draw radar[2]{};
        bool sidebar{},hasRadar{},hasFloor{};
        void clear(){sprites.clear();sidebar=hasRadar=hasFloor=false;}
    } hudInput;
    enum Page : U { None, Gear, Masks, Items, Map, Files, Details, Modal, Songs, Options, ShortSongs, Notebook, Schedule, Instrument, GiveItem, GiveMask, FilePrompt=34 };
    Page pausePage=None,dekPage=None;
    // The note prompts and exchange/confirmation pages overlay a live
    // camera. Only their UI should use the panel viewport.
    bool liveOverlay()const{
        return dekPage==Instrument || dekPage==Songs || dekPage==ShortSongs ||
               dekPage==GiveItem || dekPage==GiveMask || dekPage==Modal;
    }
    static constexpr U menuBatch=0x6b1f60;
    static constexpr U faceOverlay=0xfffabc01,pauseCapture=0xfffabc02,fileParticles=0xfffabc03,fileBadges=0xfffabc04;
    // Edge metadata for the final HUD pass. Preserve draw identity and batching.
    static constexpr U hudTL=0xfffabc10,hudBL=0xfffabc11,hudTR=0xfffabc12,hudBR=0xfffabc13;
    U ownedForms{};
    bool gameplay{},pauseTabs{},tatl{};
    float tatlX{},tatlY{},tatlWidth{},tatlHeight{};
    bool menu{},title{},startupPrompt{},namePrompt{};
    void clear(){
        hudInput.clear();
#ifdef TERMINA_SESSION
        mainFinished=false;
#endif
        offerOffset=0;ownedForms=0;panelFrom=~0u;pausePage=dekPage=None;tatlWidth=tatlHeight=0;tatl=pauseTabs=gameplay=menu=title=startupPrompt=namePrompt=false;liveColors.clear();
        sunClock=~0u;mist={};shadowStep[3]=0;glowRequested=true;upperClear=0;
        atlases.clear();atlasWords=0;
        meshes.clear();sharedVertices=sharedIndices=0;
        vertices.clear();indices.clear();draws.clear();pixels.clear();images.clear();
    }
};
}
