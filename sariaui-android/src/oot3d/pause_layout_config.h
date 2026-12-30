// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#ifndef SARIA_PORT_LAYOUT
#include <QSettings>
#endif
#include "oot3d/pause_color_settings.h"
#include "oot3d/pause_menu.h"
#include "oot3d/pause_prompt_layout.h"

namespace OOT3D::PauseLayoutConfig {

// Read the presentation authored for the native game pause screen. Both
// desktop and Android must apply it after merging the release defaults.
inline float ReadFloat(const QSettings& config, const QString& key, float fallback, float low,
                       float high) {
    bool ok = false;
    const float value = config.value(key, fallback).toFloat(&ok);
    return ok && std::isfinite(value) ? std::clamp(value, low, high) : fallback;
}

inline PauseMenu::Layout ReadMenu(QSettings& config) {
    const auto& pause_names=OOT3D::PauseMenu::Names;
    OOT3D::PauseMenu::Layout pause_layout{};
    for(unsigned i=0;i<pause_layout.size();++i) {
        config.beginGroup(QStringLiteral("PauseScreen/")+QString::fromLatin1(pause_names[i]));
        const auto read=[&](const char* key,float fallback,float low,float high) {
            bool ok=false;float v=config.value(QString::fromLatin1(key),fallback).toFloat(&ok);
            return ok && std::isfinite(v)?std::clamp(v,low,high):fallback;
        };
        pause_layout[i]={read("x",0,-400,400),read("y",0,-240,240),read("scale",1,.1f,3)};
        if(OOT3D::PauseMenu::IsLowerGear(static_cast<OOT3D::PauseMenu::Part>(i)))
            pause_layout.gear_vertical[i-OOT3D::PauseMenu::GearBottomLeft]=
                config.value(QStringLiteral("vertical"),false).toBool();
        config.endGroup();
    }
    // Start the dungeon parchment/title at the user's existing overworld banner pose.
    for(auto part:{OOT3D::PauseMenu::DungeonLocationPaper,OOT3D::PauseMenu::DungeonLocationTitle}) {
        const QString prefix=QStringLiteral("PauseScreen/")+QString::fromLatin1(pause_names[part])+QStringLiteral("/");
        if(!config.contains(prefix+QStringLiteral("x"))) {
            const auto p=pause_layout[OOT3D::PauseMenu::LocationBanner];pause_layout[part]=p;
            config.setValue(prefix+QStringLiteral("x"),p.x);
            config.setValue(prefix+QStringLiteral("y"),p.y);
            config.setValue(prefix+QStringLiteral("scale"),p.scale);
        }
    }
    // Preserve existing sidebar placements once while separating their contents.
    for(auto [part,stone]:std::array{
            std::pair{OOT3D::PauseMenu::DungeonItems,OOT3D::PauseMenu::DungeonLeft},
            std::pair{OOT3D::PauseMenu::DungeonFloors,OOT3D::PauseMenu::DungeonRight}}) {
        const QString prefix=QStringLiteral("PauseScreen/")+QString::fromLatin1(pause_names[part])+QStringLiteral("/");
        if(!config.contains(prefix+QStringLiteral("x"))) {
            const auto p=pause_layout[stone];pause_layout[part]=p;
            config.setValue(prefix+QStringLiteral("x"),p.x);
            config.setValue(prefix+QStringLiteral("y"),p.y);
            config.setValue(prefix+QStringLiteral("scale"),p.scale);
        }
    }
    // Seed the new map controls from the former shared item/map pose once.
    // Persist immediately so later item edits cannot change the map on restart.
    if(!config.contains(QStringLiteral("PauseScreen/map/x"))) {
        const auto pose=pause_layout[OOT3D::PauseMenu::Items];
        pause_layout[OOT3D::PauseMenu::Map]=pose;
        config.setValue(QStringLiteral("PauseScreen/map/x"),pose.x);
        config.setValue(QStringLiteral("PauseScreen/map/y"),pose.y);
        config.setValue(QStringLiteral("PauseScreen/map/scale"),pose.scale);
    }
    pause_layout.horizontal=config.value(QStringLiteral("PauseScreen/horizontal"),false).toBool();
    pause_layout.stack_background=config.value(QStringLiteral("PauseScreen/stack_background"),false).toBool();
    const float header_y=config.value(QStringLiteral("PauseScreen/header_y"),0).toFloat();
    pause_layout.header_y=std::isfinite(header_y)?std::clamp(header_y,-240.f,240.f):0;
    const auto read_pause_float = [&](const QString& key, float fallback, float lo, float hi) {
        return ReadFloat(config, key, fallback, lo, hi);
    };
    pause_layout.tab_shadow.enabled=config.value(QStringLiteral("PauseScreen/tab_shadow/enabled"),true).toBool();
    pause_layout.tab_shadow.softness=read_pause_float(QStringLiteral("PauseScreen/tab_shadow/softness"),3,.5f,12);
    pause_layout.tab_shadow.strength=read_pause_float(QStringLiteral("PauseScreen/tab_shadow/strength"),.5f,0,1);
    pause_layout.tab_shadow.x=read_pause_float(QStringLiteral("PauseScreen/tab_shadow/x"),0,-12,12);
    pause_layout.tab_shadow.y=read_pause_float(QStringLiteral("PauseScreen/tab_shadow/y"),1,-12,12);
    pause_layout.map_darkness=read_pause_float(QStringLiteral("PauseScreen/map/darkness"),0,0,1);
    pause_layout.world_skulltula_x=read_pause_float(QStringLiteral("PauseScreen/map/skulltula_x"),0,-200,200);
    pause_layout.world_skulltula_y=read_pause_float(QStringLiteral("PauseScreen/map/skulltula_y"),0,-120,120);
    pause_layout.world_skulltula_scale=read_pause_float(QStringLiteral("PauseScreen/map/skulltula_scale"),1,.25f,3);
    pause_layout.world_map_time_tint=config.value(QStringLiteral("PauseScreen/map/time_of_day_tint"),false).toBool();
    pause_layout.hide_dungeon_floor_stones=config.value(QStringLiteral("PauseScreen/dungeon_floors/hide_stones"),false).toBool();
    pause_layout.dungeon_floor_growth.enabled=config.value(QStringLiteral("PauseScreen/dungeon_floors/grow_selected"),false).toBool();
    pause_layout.dungeon_floor_growth.size=read_pause_float(QStringLiteral("PauseScreen/dungeon_floors/selected_size"),1.25f,1,2);
    pause_layout.dungeon_floor_growth.speed=read_pause_float(QStringLiteral("PauseScreen/dungeon_floors/growth_speed"),1,.1f,5);
    pause_layout.dungeon_cursor_scale=read_pause_float(QStringLiteral("PauseScreen/dungeon_floors/cursor_scale"),1,.25f,3);
    pause_layout.dungeon_brightness=read_pause_float(QStringLiteral("PauseScreen/dungeon_map/brightness"),1,0,1);
    pause_layout.dungeon_spacing={read_pause_float(QStringLiteral("PauseScreen/dungeon_items/spacing"),1,.2f,3),
        read_pause_float(QStringLiteral("PauseScreen/dungeon_floors/spacing"),1,.2f,3)};
    pause_layout.background_darkness=read_pause_float(QStringLiteral("PauseScreen/background_darkness"),0,0,1);
    auto& vignette=pause_layout.background_vignette;
    vignette.enabled=config.value(QStringLiteral("PauseScreen/background_vignette/enabled"),vignette.enabled).toBool();
    vignette.width_percent=read_pause_float(QStringLiteral("PauseScreen/background_vignette/width_percent"),vignette.width_percent,0,50);
    vignette.height_percent=read_pause_float(QStringLiteral("PauseScreen/background_vignette/height_percent"),vignette.height_percent,0,100);
    vignette.opacity=read_pause_float(QStringLiteral("PauseScreen/background_vignette/opacity"),vignette.opacity,0,1);
    pause_layout.bottom_gradient=config.value(QStringLiteral("PauseScreen/bottom_gradient/enabled"),pause_layout.bottom_gradient).toBool();
    pause_layout.bottom_gradient_width_percent=read_pause_float(QStringLiteral("PauseScreen/bottom_gradient/width_percent"),pause_layout.bottom_gradient_width_percent,0,100);
    pause_layout.bottom_gradient_height=read_pause_float(QStringLiteral("PauseScreen/bottom_gradient/height"),pause_layout.bottom_gradient_height,1,240);
    pause_layout.bottom_gradient_opacity=read_pause_float(QStringLiteral("PauseScreen/bottom_gradient/opacity"),pause_layout.bottom_gradient_opacity,0,1);
    pause_layout.selection_grow_seconds=read_pause_float(QStringLiteral("PauseScreen/selection_grow_seconds"),0.f,0.f,1.f);
    pause_layout.transition_seconds=read_pause_float(QStringLiteral("PauseScreen/transition_seconds"),OOT3D::PauseMenu::DefaultTransitionSeconds,.02f,2.f);
    pause_layout.slot_content_scale=read_pause_float(QStringLiteral("PauseScreen/slot_content_scale"),1.f,.25f,2.f);
    pause_layout.slot_spacing=read_pause_float(QStringLiteral("PauseScreen/slot_spacing"),1.f,.25f,2.f);
    pause_layout.slot_content_x=read_pause_float(QStringLiteral("PauseScreen/slot_content_x"),0.f,-240.f,240.f);
    pause_layout.slot_content_y=read_pause_float(QStringLiteral("PauseScreen/slot_content_y"),0.f,-240.f,240.f);
    pause_layout.preview_rotation_speed=read_pause_float(QStringLiteral("PauseScreen/preview_rotation_speed"),1.f,.25f,5.f);
    pause_layout.map_frame={
        config.value(QStringLiteral("PauseScreen/map_frame/enabled"),true).toBool(),
        read_pause_float(QStringLiteral("PauseScreen/map_frame/x"),0,-2000,2000),
        read_pause_float(QStringLiteral("PauseScreen/map_frame/y"),0,-2000,2000),
        read_pause_float(QStringLiteral("PauseScreen/map_frame/width"),1,.25f,10),
        read_pause_float(QStringLiteral("PauseScreen/map_frame/height"),1,.25f,10),
        read_pause_float(QStringLiteral("PauseScreen/map_frame/left"),0,-2000,2000),
        read_pause_float(QStringLiteral("PauseScreen/map_frame/right"),0,-2000,2000),
        read_pause_float(QStringLiteral("PauseScreen/map_frame/top"),0,-2000,2000),
        read_pause_float(QStringLiteral("PauseScreen/map_frame/bottom"),0,-2000,2000)};
    for(unsigned i=0;i<pause_layout.map_frame.pieces.size();++i) {
        const QString prefix=QStringLiteral("PauseScreen/map_frame/piece_%1/").arg(i);
        pause_layout.map_frame.pieces[i]={
            read_pause_float(prefix+QStringLiteral("x"),0,-2000,2000),
            read_pause_float(prefix+QStringLiteral("y"),0,-2000,2000),
            read_pause_float(prefix+QStringLiteral("scale"),1,.05f,10)};
    }
    pause_layout.map_frame.cut_x=read_pause_float(QStringLiteral("PauseScreen/map_frame/cut_x"),0,-2000,2000);
    pause_layout.map_frame.cut_y=read_pause_float(QStringLiteral("PauseScreen/map_frame/cut_y"),0,-2000,2000);
    pause_layout.map_frame.cut_scale=read_pause_float(QStringLiteral("PauseScreen/map_frame/cut_scale"),1,.05f,10);
    pause_layout.map_frame.darkness=read_pause_float(QStringLiteral("PauseScreen/map_frame/darkness"),0,0,1);
    pause_layout.map_extension={
        config.value(QStringLiteral("PauseScreen/map/extension_enabled"),false).toBool(),
        read_pause_float(QStringLiteral("PauseScreen/map/extension_width"),80,0,400),
        read_pause_float(QStringLiteral("PauseScreen/map/extension_blur"),18,0,40),
        read_pause_float(QStringLiteral("PauseScreen/map/extension_darkness"),0,0,1)};
    pause_layout.map_side_shadows=config.value(QStringLiteral("PauseScreen/map/side_shadows"),false).toBool();
    pause_layout.map_shadow={read_pause_float(QStringLiteral("PauseScreen/map/shadow_width"),1,.1f,4),
        read_pause_float(QStringLiteral("PauseScreen/map/shadow_opacity"),.45f,0,1)};
    for(unsigned i=0;i<pause_layout.map_backgrounds.size();++i) {
        const QString prefix=QStringLiteral("PauseScreen/map_background_%1/").arg(i);
        auto& b=pause_layout.map_backgrounds[i];
        b.pose={read_pause_float(prefix+QStringLiteral("x"),b.pose.x,-400,400),
            read_pause_float(prefix+QStringLiteral("y"),0,-240,240),
            read_pause_float(prefix+QStringLiteral("scale"),1,.1f,3)};
        b.darkness=read_pause_float(prefix+QStringLiteral("darkness"),0,0,1);
    }
    pause_layout.world_parchment_blend=read_pause_float(QStringLiteral("PauseScreen/world_parchments/blend"),18,0,80);
    pause_layout.world_parchment_darkness=read_pause_float(QStringLiteral("PauseScreen/world_parchments/darkness"),0,0,1);
    pause_layout.world_map_outline=config.value(QStringLiteral("PauseScreen/world_parchments/outline"),true).toBool();
    pause_layout.world_map_shadow_opacity=read_pause_float(QStringLiteral("PauseScreen/world_parchments/shadow_opacity"),.35f,0,1);
    pause_layout.world_map_shadow_width=read_pause_float(QStringLiteral("PauseScreen/world_parchments/shadow_width"),8,0,48);
    pause_layout.world_map_top_fade.enabled=config.value(QStringLiteral("PauseScreen/world_parchments/top_fade/enabled"),false).toBool();
    pause_layout.world_map_top_fade.opacity=read_pause_float(QStringLiteral("PauseScreen/world_parchments/top_fade/opacity"),.65f,0,1);
    pause_layout.world_map_top_fade.height=read_pause_float(QStringLiteral("PauseScreen/world_parchments/top_fade/height"),48,1,240);
    pause_layout.world_map_top_fade.y=read_pause_float(QStringLiteral("PauseScreen/world_parchments/top_fade/y"),0,-240,240);
    pause_layout.world_map_top_fade.softness=read_pause_float(QStringLiteral("PauseScreen/world_parchments/top_fade/softness"),1,.2f,4);
    for(unsigned c=0;c<3;++c)
        pause_layout.world_map_top_fade.color[c]=read_pause_float(QStringLiteral("PauseScreen/world_parchments/top_fade/color_%1").arg(c),0,0,1);
    for(unsigned i=0;i<pause_layout.world_parchments.size();++i) {
        const QString prefix=QStringLiteral("PauseScreen/world_parchments/%1/").arg(i);
        auto& stack=pause_layout.world_parchments[i];
        stack.enabled=config.value(prefix+QStringLiteral("enabled"),true).toBool();
        stack.pose={read_pause_float(prefix+QStringLiteral("x"),stack.pose.x,-400,400),
            read_pause_float(prefix+QStringLiteral("y"),0,-240,240),
            read_pause_float(prefix+QStringLiteral("scale"),1,.1f,3)};
        stack.spacing=read_pause_float(prefix+QStringLiteral("spacing"),88,0,240);
    }
    pause_layout.parchment_blend=read_pause_float(QStringLiteral("PauseScreen/parchments/blend"),18,0,80);
    for(unsigned i=0;i<3;++i) {
        const QString prefix=QStringLiteral("PauseScreen/parchments/%1/").arg(i+2);
        auto& paper=pause_layout.dungeon_parchments[i];
        paper.enabled=config.value(prefix+QStringLiteral("enabled"),false).toBool();
        paper.pose={read_pause_float(prefix+QStringLiteral("x"),0,-400,400),
            read_pause_float(prefix+QStringLiteral("y"),0,-240,240),
            read_pause_float(prefix+QStringLiteral("scale"),1,.1f,3)};
    }
    {
        const QString prefix=QStringLiteral("PauseScreen/dungeon_floor_line/");
        auto& line=pause_layout.dungeon_floor_line;
        line.enabled=config.value(prefix+QStringLiteral("enabled"),true).toBool();
        line.pose={read_pause_float(prefix+QStringLiteral("x"),0,-400,400),
            read_pause_float(prefix+QStringLiteral("y"),0,-240,240),
            read_pause_float(prefix+QStringLiteral("scale"),1,.1f,3)};
        line.width=read_pause_float(prefix+QStringLiteral("width"),4,0,80);
        line.height=read_pause_float(prefix+QStringLiteral("height"),184,0,600);
        line.opacity=read_pause_float(prefix+QStringLiteral("opacity"),.8f,0,1);
        line.roundness=read_pause_float(prefix+QStringLiteral("roundness"),1,0,1);
    }
    pause_layout.dungeon_edge_shadows=config.value(QStringLiteral("PauseScreen/dungeon_map/edge_shadows"),true).toBool();
    {
        const auto prefix=QStringLiteral("PauseScreen/dungeon_map/top_shadow/");
        auto& s=pause_layout.dungeon_top_shadow;
        s.enabled=config.value(prefix+QStringLiteral("enabled"),true).toBool();
        s.height=read_pause_float(prefix+QStringLiteral("height"),32,0,240);
        s.opacity=read_pause_float(prefix+QStringLiteral("opacity"),.65f,0,1);
        s.y=read_pause_float(prefix+QStringLiteral("y"),0,-240,240);
    }
    for(unsigned side=0;side<2;++side) {
        const QString prefix=QStringLiteral("PauseScreen/dungeon_shadow_%1/").arg(side);
        auto& b=pause_layout.dungeon_blocks[side];
        b.enabled=config.value(prefix+QStringLiteral("enabled"),true).toBool();
        b.x=read_pause_float(prefix+QStringLiteral("x"),0,-600,600);
        b.y=read_pause_float(prefix+QStringLiteral("y"),0,-600,600);
        b.width=read_pause_float(prefix+QStringLiteral("width"),72,0,600);
        b.height=read_pause_float(prefix+QStringLiteral("height"),240,0,600);
        b.fade=read_pause_float(prefix+QStringLiteral("fade"),40,0,600);
        b.opacity=read_pause_float(prefix+QStringLiteral("opacity"),.65f,0,1);
        pause_layout.dungeon_background_darkness[side]=read_pause_float(
            QStringLiteral("PauseScreen/dungeon_map/background_darkness_%1").arg(side),pause_layout.map_backgrounds[side].darkness,0,1);
    }
    {
        auto& p=pause_layout.dungeon_particles;
        const QString key=QStringLiteral("PauseScreen/dungeon_map/particles/");
        pause_layout.dungeon_particles_progress=config.value(key+QStringLiteral("progress"),true).toBool();
        p.enabled=config.value(key+QStringLiteral("enabled"),false).toBool();
        p.density=std::clamp(config.value(key+QStringLiteral("density"),24).toInt(),0,int(OOT3D::FileParticles::DungeonMaxParticles));
        p.glow=read_pause_float(key+QStringLiteral("glow"),.7f,0,2);
        p.size=read_pause_float(key+QStringLiteral("size"),1,.25f,3);
        p.speed=read_pause_float(key+QStringLiteral("speed"),1,0,3);
        auto& endpoints=pause_layout.dungeon_particle_endpoints;
        endpoints.density_start=std::clamp(config.value(key+QStringLiteral("density_start"),32).toInt(),0,int(OOT3D::FileParticles::DungeonMaxParticles));
        endpoints.density_end=std::clamp(config.value(key+QStringLiteral("density_end"),192).toInt(),0,int(OOT3D::FileParticles::DungeonMaxParticles));
        endpoints.drift_start=read_pause_float(key+QStringLiteral("drift_start"),p.speed,0,6);
        endpoints.drift_end=read_pause_float(key+QStringLiteral("drift_end"),2*p.speed,0,6);
        p.spin=read_pause_float(key+QStringLiteral("spin"),1,0,3);
        p.light_strength=read_pause_float(key+QStringLiteral("light_strength"),.35f,0,1);
        p.light_radius=read_pause_float(key+QStringLiteral("light_radius"),1,.25f,3);
        p.variations=config.value(key+QStringLiteral("variations"),true).toBool();
    }
    {
        auto& fade=pause_layout.dungeon_map_top_fade;
        const QString key=QStringLiteral("PauseScreen/dungeon_map/top_fade/");
        fade.enabled=config.value(key+QStringLiteral("enabled"),false).toBool();
        fade.opacity=read_pause_float(key+QStringLiteral("opacity"),.65f,0,1);
        fade.height=read_pause_float(key+QStringLiteral("height"),48,1,240);
        fade.y=read_pause_float(key+QStringLiteral("y"),0,-240,240);
        fade.softness=read_pause_float(key+QStringLiteral("softness"),1,.2f,4);
        for(unsigned c=0;c<3;++c)
            fade.color[c]=read_pause_float(key+QStringLiteral("color_%1").arg(c),0,0,1);
    }
    {
        auto& v=pause_layout.dungeon_prompt_vignette;
        const QString key=QStringLiteral("PauseScreen/dungeon_map/prompt_vignette/");
        v.enabled=config.value(key+QStringLiteral("enabled"),true).toBool();
        v.strength=read_pause_float(key+QStringLiteral("strength"),.55f,0,1);
        v.width=read_pause_float(key+QStringLiteral("width"),128,8,600);
        v.height=read_pause_float(key+QStringLiteral("height"),72,8,240);
        v.softness=read_pause_float(key+QStringLiteral("softness"),.9f,.05f,1);
        v.x=read_pause_float(key+QStringLiteral("x"),0,-400,400);
        v.y=read_pause_float(key+QStringLiteral("y"),0,-240,240);
    }
    {
        auto& v=pause_layout.world_prompt_vignette;
        const QString key=QStringLiteral("PauseScreen/map/prompt_vignette/");
        v.enabled=config.value(key+QStringLiteral("enabled"),false).toBool();
        v.strength=read_pause_float(key+QStringLiteral("strength"),.55f,0,1);
        v.width=read_pause_float(key+QStringLiteral("width"),128,8,600);
        v.height=read_pause_float(key+QStringLiteral("height"),72,8,240);
        v.softness=read_pause_float(key+QStringLiteral("softness"),.9f,.05f,1);
        v.x=read_pause_float(key+QStringLiteral("x"),0,-400,400);
        v.y=read_pause_float(key+QStringLiteral("y"),0,-240,240);
        for(unsigned c=0;c<3;++c)
            v.color[c]=read_pause_float(key+QStringLiteral("color_%1").arg(c),0,0,1);
    }
    pause_layout.gear_panel={
        read_pause_float(QStringLiteral("PauseScreen/gear_panel/x"),0,-400,400),
        read_pause_float(QStringLiteral("PauseScreen/gear_panel/y"),0,-240,240),
        read_pause_float(QStringLiteral("PauseScreen/gear_panel/width"),1,.1f,3),
        read_pause_float(QStringLiteral("PauseScreen/gear_panel/height"),1,.05f,3)};
    if(config.contains(QStringLiteral("PauseScreen/gear_panel_lower/width"))) {
        pause_layout.gear_panel_lower={
            read_pause_float(QStringLiteral("PauseScreen/gear_panel_lower/x"),0,-400,400),
            read_pause_float(QStringLiteral("PauseScreen/gear_panel_lower/y"),37.6f,-240,240),
            read_pause_float(QStringLiteral("PauseScreen/gear_panel_lower/width"),1,.1f,3),
            read_pause_float(QStringLiteral("PauseScreen/gear_panel_lower/height"),.5f,.05f,3)};
    } else {
        // Preserve the edited panel's outer bounds when splitting it in two.
        const auto panels=OOT3D::PauseMenu::SplitGearPanel(pause_layout.gear_panel);
        pause_layout.gear_panel=panels[0];pause_layout.gear_panel_lower=panels[1];
    }
    pause_layout.arrow_shadow.enabled=config.value(QStringLiteral("PauseScreen/arrow_shadow/enabled"),true).toBool();
    pause_layout.arrow_shadow.softness=read_pause_float(QStringLiteral("PauseScreen/arrow_shadow/softness"),8,1,24);
    pause_layout.arrow_shadow.x=read_pause_float(QStringLiteral("PauseScreen/arrow_shadow/x"),0,-12,12);
    pause_layout.arrow_shadow.y=read_pause_float(QStringLiteral("PauseScreen/arrow_shadow/y"),2,-12,12);
    pause_layout.arrow_shadow.strength=read_pause_float(QStringLiteral("PauseScreen/arrow_shadow/strength"),.45f,0,1);
    for(auto [name,shadow]:std::array{
            std::pair{"header_shadow",&pause_layout.header_shadow},
            std::pair{"slots_shadow",&pause_layout.slots_shadow},
            std::pair{"background_shadow",&pause_layout.background_shadow},
            std::pair{"items_shadow",&pause_layout.items_shadow},
            std::pair{"gear_upper_shadow",&pause_layout.gear_shadows[0]},
            std::pair{"gear_lower_shadow",&pause_layout.gear_shadows[1]},
            std::pair{"dungeon_edge_shadow",&pause_layout.dungeon_edge_shadow},
            std::pair{"dungeon_left_shadow",&pause_layout.dungeon_left_shadow},
            std::pair{"dungeon_right_shadow",&pause_layout.dungeon_right_shadow}}) {
        const QString prefix=QStringLiteral("PauseScreen/")+QString::fromLatin1(name)+QStringLiteral("/");
        shadow->width=read_pause_float(prefix+QStringLiteral("width"),1,.1f,4);
        shadow->opacity=read_pause_float(prefix+QStringLiteral("opacity"),.45f,0,1);
    }
    for(auto [name,overlay]:std::array{
            std::pair{"header_overlay",&pause_layout.header_overlay},
            std::pair{"slots_overlay",&pause_layout.slots_overlay},
            std::pair{"dungeon_left_overlay",&pause_layout.dungeon_left_overlay},
            std::pair{"dungeon_right_overlay",&pause_layout.dungeon_right_overlay}}) {
        const QString prefix=QStringLiteral("PauseScreen/")+QString::fromLatin1(name)+QStringLiteral("/");
        constexpr std::array channels{"red","green","blue"};
        for(unsigned c=0;c<3;++c)
            overlay->color[c]=read_pause_float(prefix+QString::fromLatin1(channels[c]),1,0,1);
        overlay->opacity=read_pause_float(prefix+QStringLiteral("opacity"),0,0,1);
    }
    OOT3D::PauseMenu::LoadColorLayouts(config,pause_layout);
    return pause_layout;
}

inline PausePrompts::Layout ReadPrompts(const QSettings& config) {
    const auto read_pause_float = [&](const QString& key, float fallback, float lo, float hi) {
        return ReadFloat(config, key, fallback, lo, hi);
    };
    OOT3D::PausePrompts::Layout prompt_layout;
    prompt_layout.enabled=config.value(QStringLiteral("PausePrompts/enabled"),true).toBool();
    prompt_layout.scale=read_pause_float(QStringLiteral("PausePrompts/scale"),1,.1f,4);
    prompt_layout.icon_scale=read_pause_float(QStringLiteral("PausePrompts/icon_scale"),1,.1f,4);
    prompt_layout.letter_spacing=read_pause_float(QStringLiteral("PausePrompts/letter_spacing"),1,0,8);
    prompt_layout.navigation_distance=read_pause_float(QStringLiteral("PausePrompts/navigation_distance"),4,0,30);
    prompt_layout.navigation_speed=read_pause_float(QStringLiteral("PausePrompts/navigation_speed"),1,0,5);
    {
        auto& shadow=prompt_layout.map_navigation_shadow;
        const auto prefix=QStringLiteral("PausePrompts/map_navigation_shadow/");
        shadow.enabled=config.value(prefix+QStringLiteral("enabled"),true).toBool();
        shadow.x=read_pause_float(prefix+QStringLiteral("x"),0,-200,200);
        shadow.y=read_pause_float(prefix+QStringLiteral("y"),0,-240,240);
        shadow.width=read_pause_float(prefix+QStringLiteral("width"),64,8,200);
        shadow.height=read_pause_float(prefix+QStringLiteral("height"),100,8,240);
        shadow.opacity=read_pause_float(prefix+QStringLiteral("opacity"),.45f,0,1);
        shadow.softness=read_pause_float(prefix+QStringLiteral("softness"),.7f,.01f,1);
    }
    prompt_layout.lower.pose={read_pause_float(QStringLiteral("PausePrompts/lower/x"),0,-400,400),
        read_pause_float(QStringLiteral("PausePrompts/lower/y"),0,-240,240),
        read_pause_float(QStringLiteral("PausePrompts/lower/scale"),1,.1f,4)};
    prompt_layout.lower.spacing=read_pause_float(QStringLiteral("PausePrompts/lower/spacing"),8,-20,100);
    for(unsigned i=0;i<prompt_layout.prompts.size();++i) {
        const auto prefix=QStringLiteral("PausePrompts/")+
            QString::fromLatin1(OOT3D::PausePrompts::Names[i])+QStringLiteral("/");
        const auto read_pose=[&](const QString& group,OOT3D::PausePrompts::Pose& pose) {
            pose={read_pause_float(group+QStringLiteral("x"),0,-400,400),
                read_pause_float(group+QStringLiteral("y"),0,-240,240),
                read_pause_float(group+QStringLiteral("scale"),1,.1f,4)};
        };
        read_pose(prefix,prompt_layout.prompts[i].group);
        read_pose(prefix+QStringLiteral("button/"),prompt_layout.prompts[i].button);
    }
    return prompt_layout;
}

inline void Load(QSettings& config) {
    PausePrompts::SetLayout(ReadPrompts(config), false);
    PauseMenu::SetLayout(ReadMenu(config), false);
}

} // namespace OOT3D::PauseLayoutConfig
