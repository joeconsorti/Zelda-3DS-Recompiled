// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "frame.hpp"
#ifdef ZELDA_LOCAL_RENDERER
#include "renderer_runtime.hpp"
#endif

namespace saria::port {
// Scale the signed CMB offset to small coplanar separation on D16. Applying raw -512 as
// 512 whole D16 steps brings a distant river in front of solid geometry.
// The independent UI depth field is already expressed in buffer steps.
inline constexpr float sceneDepthBias(U fragment){
    return float(int16_t(fragment>>16))*(1.f/256.f);
}
// Convert the authored offset to units of the active depth attachment.
// Match the prepared materials rather than their changing draw order.
inline float sceneDepthBias(const Draw& d,const U* material,float depthSteps=1.f){
    // Woodfall's poison shell samples nm_dokuwt_01 twice. Far from the
    // camera it rounds to the rock's D16 value and fails LESS in bands.
    constexpr U poison=preparedTexture|(19661216u/4u);
    if(material[2]==0x4001 && d.count==621 && d.mode==SceneModes+6 &&
       material[layerStart]==poison && material[layerStart+layerWords]==poison)
        return -depthSteps;

    // In the opening forest the additive blue glow sits about 0.3 D16
    // steps in front of the opaque sky. Its half-step offset still lets
    // the two round to equal depth along moving diagonals. Give just this
    // pass a full step on D16. Keep LESS and all foreground depth tests.
    constexpr U forestSky=preparedTexture|(441719952u/4u);
    if(depthSteps==1.f && material[2]==0xff800001u && material[0]==14 &&
       d.mode==SceneModes+6 && d.count==360 && material[layerStart]==forestSky)
        return -1.f;
    return sceneDepthBias(material[2])*depthSteps;
}
#ifdef ZELDA_LOCAL_RENDERER
using MaterialState=zelda::renderer::State;
using MaterialEntry=zelda::renderer::Entry;
#else
struct MaterialState {
    uint8_t depth,write,compare,blend,source,destination,operation,cull;
    bool operator==(const MaterialState&)const=default;
};
struct MaterialEntry {
    U offset;
    uint16_t program;
    uint8_t pipeline;
    uint16_t lighting; // distribution, normal-map slot and Z reconstruction
};
#endif
inline Wide hashMaterial(Wide key,const unsigned char* bytes,U count){
    for(U i=0;i<count;++i)key=(key^bytes[i])*1099511628211ull;
    return key;
}
template<class Memory>
MaterialEntry copiedMaterial(const Memory& ram,U address,U table){
#if defined(ZELDA_LOCAL_RENDERER) || __has_include("material_keys.inc")
#ifdef ZELDA_LOCAL_RENDERER
    using Key=zelda::renderer::Key;
    const auto& keys=zelda::renderer::keys;
#else
    struct Key {Wide value;MaterialEntry entry;};
    static constexpr Key keys[]={
#include "material_keys.inc"
    };
#endif
    const auto* m=ram.at(address,348);
    if(!m || !table)return {};
    U count=ram.get(address+0x120);
    if(count<1 || count>6)return {};
    Wide key=hashMaterial(14695981039346656037ull,m,1);
    key=hashMaterial(key,m+4,1);
    key=hashMaterial(key,m+0xdc,5);
    key=hashMaterial(key,m+0xf0,8);
    key=hashMaterial(key,m+0x134,14);
    for(U i=0;i<count;++i){
        const U index=ram.get(address+0x124+2*i)&65535;
        const Wide src=Wide(table)+40*index;
        if(src>UINT32_MAX || !ram.at(U(src),40))return {};
        key=hashMaterial(key,ram.at(U(src),40),40);
    }
    auto it=std::lower_bound(std::begin(keys),std::end(keys),key,
        [](const Key& a,Wide b){return a.value<b;});
    if(it!=std::end(keys) && it->value==key)return it->entry;
#else
    (void)ram;(void)address;(void)table;
#endif
    return {};
}
#ifdef ZELDA_LOCAL_RENDERER
using UiProgram=zelda::renderer::Interface;
#else
struct UiProgram {
    Wide key;
    U program;
    bool second;
};
#endif
inline UiProgram uiProgram(const unsigned char* stages,U count){
#if defined(ZELDA_LOCAL_RENDERER) || __has_include("ui_materials.inc")
    if(!stages || !count || count>6)return {};
#ifdef ZELDA_LOCAL_RENDERER
    const auto& entries=zelda::renderer::interfaces;
#else
    static constexpr UiProgram entries[]={
#include "ui_materials.inc"
    };
#endif
    // Match the compiler's active fields, ignoring per-stage tail padding.
    Wide key=14695981039346656037ull;
    for(U i=0;i<count;++i)key=hashMaterial(key,stages+40*i,38);
    auto it=std::lower_bound(std::begin(entries),std::end(entries),key,
        [](const UiProgram& e,Wide k){return e.key<k;});
    if(it!=std::end(entries) && it->key==key)return *it;
#else
    (void)stages;(void)count;
#endif
    return {};
}
#if defined(ZELDA_LOCAL_RENDERER) || __has_include("material_states.inc")
#ifdef ZELDA_LOCAL_RENDERER
inline constexpr U materialCount=zelda::renderer::profile::material_states;
inline constexpr U materialBaseCount=zelda::renderer::profile::base;
inline const auto& materialStates=zelda::renderer::states;
inline const auto& materialShaders=zelda::renderer::stages;
#else
inline constexpr MaterialState materialStates[]={
#include "material_states.inc"
};
inline constexpr U materialCount=std::size(materialStates);
// The generator writes unique hardware states first. Additional routes
// duplicate a state to split its fragment programs into smaller modules.
// Simple materials use the original state, never one of those extra routes.
inline constexpr U materialBaseCount=[]{
    for(U i=0;i<materialCount;++i)
        for(U j=0;j<i;++j)if(materialStates[i]==materialStates[j])return i;
    return materialCount;
}();
inline constexpr const char* materialShaders[]={
#include "material_shaders.inc"
};
static_assert(std::size(materialShaders)==materialCount);
#endif
inline MaterialEntry materialFor(Wide offset){
#ifdef ZELDA_LOCAL_RENDERER
    const auto& entries=zelda::renderer::entries;
#else
    static constexpr MaterialEntry entries[]={
#include "material_index.inc"
    };
#endif
    auto it=std::lower_bound(std::begin(entries),std::end(entries),offset,
        [](const MaterialEntry& e,Wide key){return e.offset<key;});
    return it!=std::end(entries) && it->offset==offset?*it:MaterialEntry{};
}
#else
// Code-only builds have no private archive or generated material functions.
inline constexpr MaterialState materialStates[1]{};
inline constexpr U materialCount=0,materialBaseCount=0;
inline constexpr const char* materialShaders[]={nullptr};
inline MaterialEntry materialFor(Wide){return {};}
#endif
}
