// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "pixels.hpp"
#include "oot3d/android_touch_items.h"
#include "oot3d/title_prompt.h"
#include "oot3d/input.h"
#include "oot3d/interpolation.h"
#include "oot3d/dpad_hud.h"
#include "oot3d/textbox_interpolation_hooks.h"
#include "oot3d/textbox_open.h"
#include "oot3d/game_control_options.h"
#include "oot3d/menu_cursor_draw.h"
#include "oot3d/pause_prompts.h"
#include "oot3d/save_loading.h"
#include "oot3d/hud_buttons.h"
#include "oot3d/pause_shadow.h"
#include "oot3d/save_quit_backdrop.h"
#include "oot3d/dungeon_sides.h"
#include "oot3d/gear_panel.h"
#include "oot3d/map_extension.h"
#include "oot3d/map_particles.h"
#include "oot3d/world_map.h"
#include "oot3d/world_map_clouds.h"
#include "oot3d/remote_names.h"

namespace saria::port {
struct PlusMemory {
    Memory& ram;
    std::optional<U> Read(U at)const{
        if(!ram.at(at,4))return {};
        return ram.get(at);
    }
    void Write(U at,U value){ram.put(at,value);}
    void Write8(U at,unsigned char value){if(auto p=ram.at(at,1))*p=value;}
    bool Mapped(U at,U n)const{return n && ram.at(at,n);}
    auto GetPointer(U at)const{return ram.at(at,1);}
    bool ReadWords(U at,std::span<U> values)const{
        auto p=ram.at(at,values.size_bytes());
        if(!p)return false;
        std::memcpy(values.data(),p,values.size_bytes());
        return true;
    }
    template<class T> bool store(U at,std::span<const T> values){
        auto p=ram.at(at,values.size_bytes());
        if(!p)return false;
        std::memcpy(p,values.data(),values.size_bytes());
        return true;
    }
    bool WriteWords(U at,std::span<const U> values){return store(at,values);}
    bool WriteFloats(U at,std::span<const float> values){return store(at,values);}
};
struct PlusRegisters {
    std::array<U,16>& r;
    std::array<U,64>& fp;
    U& flags;
    U& fpscr;
    auto& Regs(){return r;}
    auto& ExtRegs(){return fp;}
    U Cpsr()const{return flags;}
    U Fpscr()const{return fpscr;}
    void SetCpsr(U v){flags=v;}
    void SetFpscr(U v){fpscr=v;}
};
struct PlusPresentation {
    using u32=U;
    using u8=std::uint8_t;
    using u64=std::uint64_t;
    using UiFiles=OOT3D::MasterQuest::OrdinaryFiles;
    OOT3D::TitleScreen::FadeOverride oot_title_fade;
    OOT3D::Interpolation::Hook oot_interpolation;
    OOT3D::TitlePrompt::Hook oot_title_prompt;
    OOT3D::HUD::RoutingState oot_hud_routing;
    unsigned oot_touch_items{};
    OOT3D::PauseMenu::Hook oot_pause;
    OOT3D::DeathMenu::Hook oot_death_menu;
    OOT3D::PauseShadow::Hook oot_map_shadow;
    OOT3D::HUDButtons::Hook oot_hud_buttons;
    std::array<OOT3D::DPad::Mesh,OOT3D::DPad::TextureCount> oot_dpad;
    OOT3D::DPad::NaviDisplay oot_navi_display;
    OOT3D::PauseDescription::Hook oot_description;
    OOT3D::Shops::UpdateHook oot_shop_description;
    OOT3D::PauseFramerate::Hook oot_pause_framerate;
    OOT3D::Ocarina::Hook oot_ocarina;
    OOT3D::Ocarina::PlaybackNoteFilter oot_playback_note_filter;
    OOT3D::PauseHeader::Hook oot_header;
    OOT3D::PausePrompts::Hook oot_pause_prompts,oot_death_prompts;
    OOT3D::FileSelect::Hook oot_file_select;
    unsigned oot_keyboard_frames=0,oot_keyboard_reports=0;
    std::array<u32,10> oot_keyboard_signature{};
    OOT3D::SaveLoading::Hook oot_save_loading,oot_death_loading;
    OOT3D::BossChallenge::Hook oot_boss_challenge;
    OOT3D::MasterQuest::Hook oot_master_quest;
    OOT3D::PauseShadow::Hook oot_panel_shadow,oot_header_shadow;
    std::optional<OOT3D::PauseShadow::Rect> oot_pause_textbox;
    OOT3D::SaveMenu::QuitBackdrop oot_quit_backdrop;
    OOT3D::GearPanel::Hook oot_gear_panel;
    OOT3D::PauseShadow::MapEdges oot_map_edges;
    OOT3D::PauseShadow::ArrowHook oot_arrow_shadow;
    OOT3D::PauseShadow::TabHook oot_tab_shadow;
    OOT3D::DungeonSides::Hook oot_dungeon_sides;
    OOT3D::MapExtension::Hook oot_map_extension;
    OOT3D::MapParticles::Hook oot_map_particles;
    OOT3D::WorldMap::Hook oot_world_map;
    OOT3D::WorldMap::Clouds oot_world_clouds;
    static auto uiPixel(std::uint64_t bits,unsigned x,unsigned y){
        U pixel=etc(reinterpret_cast<const u8*>(&bits),x,y,false);
        return std::array{u8(pixel),u8(pixel>>8),u8(pixel>>16)};
    }
    void dispatch(U swi,PlusMemory& guest,PlusRegisters regsView,std::int64_t ticks,bool& handled){
        auto& memory=guest;
        auto GuestCPU=[&]()->PlusRegisters&{return regsView;};
        auto uiTime=[&]{return ticks;};
        auto uiSupported=[]{return true;};
#define SARIA_NATIVE_PRESENTATION
#define LOG_INFO(...) ((void)0)
#define LOG_WARNING(...) ((void)0)
#include "oot3d/presentation_dispatch.inc"
#undef LOG_WARNING
#undef LOG_INFO
#undef SARIA_NATIVE_PRESENTATION
        handled=false;
    }
};
}
