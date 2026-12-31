// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "cache.hpp"
#include "local_profile.hpp"

// Exactly the reference array sizes and field layout. Fixed storage is
// populated once, before the first frame. No heap lookup in materialFor,
// copiedMaterial, the grass path or the draw loop.
namespace zelda::renderer {
inline std::array<Entry,profile::material_index> entries{};
inline std::array<Key,profile::material_keys> keys{};
inline std::array<State,profile::material_states> states{};
inline std::array<Interface,profile::ui_materials> interfaces{};
inline std::array<std::uint8_t,profile::simple_materials> simple{};
inline std::array<Route,profile::material_routes> routes{};
inline std::array<std::uint32_t,profile::mm_curves> lighting{};
inline std::array<std::uint32_t,profile::scene_groups> groups{};
inline std::array<const char*,profile::material_shaders> stages{};
inline std::array<const char*,profile::desktop> desktop{};
inline std::vector<Module> programs;
inline const Module* lookup(std::string_view name){
    for(auto& p:programs)if(p.name==name)return &p;
    return nullptr;
}
}
