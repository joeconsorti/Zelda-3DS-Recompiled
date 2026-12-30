// Copyright 2026 SariaUI contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#ifndef SARIA_PORT_LAYOUT
#include <QSettings>
#include <QString>
#endif
#include "oot3d/boss_challenge_layout.h"
#include "oot3d/death_menu.h"
#include "oot3d/file_select.h"
#include "oot3d/hud_defaults.h"
#include "oot3d/ocarina.h"
#include "oot3d/save_menu.h"
#include "oot3d/title_hooks.h"

namespace OOT3D::AuthoredScreenConfig {
// Qt desktop and Android consume the same authored layout, including hit regions.
inline void LoadMainGameMenus(QSettings& settings) {
    const auto readFloat = [&](const QString& key, float fallback, float low, float high) {
        bool ok = false;
        const float value = settings.value(key, fallback).toFloat(&ok);
        return ok && std::isfinite(value) ? std::clamp(value, low, high) : fallback;
    };
    OOT3D::BossChallenge::Layout boss_layout;
    for(unsigned i=0;i<OOT3D::BossChallenge::Count;++i) {
        const auto group=QStringLiteral("BossChallenge/")+QString::fromLatin1(OOT3D::BossChallenge::Names[i])+QStringLiteral("/");
        auto& p=boss_layout[i];
        p={readFloat(group+QStringLiteral("x"),p.x,-400,400),
            readFloat(group+QStringLiteral("y"),p.y,-240,240),
            readFloat(group+QStringLiteral("scale"),p.scale,.1f,3)};
        if(i==OOT3D::BossChallenge::Background || i==OOT3D::BossChallenge::Background2) {
            auto& darkness=boss_layout.background_darkness[i-OOT3D::BossChallenge::Background];
            darkness=readFloat(group+QStringLiteral("darkness"),darkness,0,1);
        }
    }
    boss_layout.corner_radius=readFloat(QStringLiteral("BossChallenge/preview/corner_radius"),0,0,32);
    boss_layout.panel_darkness=readFloat(QStringLiteral("BossChallenge/preview/darkness"),0,0,1);
    boss_layout.inner_shadow_width=readFloat(QStringLiteral("BossChallenge/border/inner_shadow_width"),4,0,24);
    boss_layout.inner_shadow_opacity=readFloat(QStringLiteral("BossChallenge/border/inner_shadow_opacity"),.35f,0,1);
    boss_layout.border_darkness=readFloat(QStringLiteral("BossChallenge/border/darkness"),0,0,1);
    boss_layout.border_enabled=settings.value(QStringLiteral("BossChallenge/border/enabled"),true).toBool();
    boss_layout.border_bottom=settings.value(QStringLiteral("BossChallenge/border/bottom"),true).toBool();
    boss_layout.shadow_opacity=readFloat(QStringLiteral("BossChallenge/preview/shadow_opacity"),boss_layout.shadow_opacity,0,1);
    boss_layout.shadow_softness=readFloat(QStringLiteral("BossChallenge/preview/shadow_softness"),boss_layout.shadow_softness,0,40);
    boss_layout.two_columns=settings.value(QStringLiteral("BossChallenge/two_columns"),true).toBool();
    boss_layout.horizontal=settings.value(QStringLiteral("BossChallenge/horizontal"),false).toBool();
    boss_layout.spacing_x=readFloat(QStringLiteral("BossChallenge/spacing_x"),4,-50,200);
    boss_layout.spacing_y=readFloat(QStringLiteral("BossChallenge/spacing_y"),2,-25,120);
    OOT3D::BossChallenge::SetLayout(boss_layout,false);
    OOT3D::DeathMenu::Layout death_layout{};
    for(unsigned i=0;i<OOT3D::DeathMenu::Count;++i) {
        const auto group=QStringLiteral("DeathMenu/")+QString::fromLatin1(OOT3D::DeathMenu::Names[i])+QStringLiteral("/");
        death_layout[i]={readFloat(group+QStringLiteral("x"),0,-400,400),
            readFloat(group+QStringLiteral("y"),0,-240,240),
            readFloat(group+QStringLiteral("scale"),1,.1f,3)};
    }
    OOT3D::DeathMenu::SetLayout(death_layout,false);
    OOT3D::SaveMenu::Layout save_layout;
    save_layout.darkness=readFloat(QStringLiteral("SaveMenu/darkness"),.45f,0,1);
    save_layout.hide_header=settings.value(QStringLiteral("SaveMenu/hide_header"),false).toBool();
    for(unsigned i=0;i<OOT3D::SaveMenu::Count;++i) {
        const auto group=QStringLiteral("SaveMenu/")+QString::fromLatin1(OOT3D::SaveMenu::Names[i])+QStringLiteral("/");
        save_layout[i]={readFloat(group+QStringLiteral("x"),0,-400,400),
            readFloat(group+QStringLiteral("y"),0,-240,240),
            readFloat(group+QStringLiteral("scale"),1,.1f,3)};
    }
    for(unsigned i=0;i<2;++i) {
        const auto group=QStringLiteral("SaveMenu/prompts/%1/").arg(i);
        save_layout.prompts[i]={readFloat(group+QStringLiteral("x"),0,-400,400),
            readFloat(group+QStringLiteral("y"),0,-240,240),
            readFloat(group+QStringLiteral("scale"),1,.1f,3)};
    }
    OOT3D::SaveMenu::SetLayout(save_layout,false);
    OOT3D::FileSelect::Layout file_layout;
    file_layout.backgrounds_enabled=settings.value(QStringLiteral("FileSelect/backgrounds/enabled"),true).toBool();
    for(unsigned i=0;i<file_layout.backgrounds.size();++i) {
        const auto group=QStringLiteral("FileSelect/backgrounds/")+QString::number(i)+QStringLiteral("/");
        auto& b=file_layout.backgrounds[i];
        b.pose={readFloat(group+QStringLiteral("x"),b.pose.x,-400,400),
            readFloat(group+QStringLiteral("y"),b.pose.y,-240,240),
            readFloat(group+QStringLiteral("scale"),b.pose.scale,.1f,3)};
        b.darkness=readFloat(group+QStringLiteral("darkness"),0,0,1);
    }
    file_layout.stones={readFloat(QStringLiteral("FileSelect/stones/x"),0,-400,400),
        readFloat(QStringLiteral("FileSelect/stones/y"),0,-240,240),
        readFloat(QStringLiteral("FileSelect/stones/scale"),1,.1f,4)};
    file_layout.stone_shadow_opacity=readFloat(QStringLiteral("FileSelect/stones/shadow_opacity"),.55f,0,1);
    file_layout.stone_spacing=readFloat(QStringLiteral("FileSelect/stones/spacing"),1,0,4);
    file_layout.stone_ease_out=readFloat(QStringLiteral("FileSelect/stones/ease_out"),2,0,4);
    file_layout.stone_focus_grow=settings.value(QStringLiteral("FileSelect/stones/focus_grow"),false).toBool();
    file_layout.stone_focus_seconds=readFloat(QStringLiteral("FileSelect/stones/focus_seconds"),.1f,0,.3f);
    file_layout.seed_text={readFloat(QStringLiteral("FileSelect/seed_text/x"),0,-400,400),
        readFloat(QStringLiteral("FileSelect/seed_text/y"),0,-240,240),
        readFloat(QStringLiteral("FileSelect/seed_text/scale"),1,.1f,4)};
    file_layout.room_id_gap=readFloat(QStringLiteral("FileSelect/seed_text/room_id_gap"),3,0,60);
    file_layout.randomizer_badge={readFloat(QStringLiteral("FileSelect/randomizer_badge/x"),0,-400,400),
        readFloat(QStringLiteral("FileSelect/randomizer_badge/y"),0,-240,240),
        readFloat(QStringLiteral("FileSelect/randomizer_badge/scale"),1,.1f,4)};
    file_layout.randomizer_badge_color={
        readFloat(QStringLiteral("FileSelect/randomizer_badge/color_r"),1,0,1),
        readFloat(QStringLiteral("FileSelect/randomizer_badge/color_g"),.18f,0,1),
        readFloat(QStringLiteral("FileSelect/randomizer_badge/color_b"),.18f,0,1)};
    {
        const auto group=QStringLiteral("FileSelect/seed_text/shadow/");
        auto& s=file_layout.seed_shadow;
        s.enabled=settings.value(group+QStringLiteral("enabled"),s.enabled).toBool();
        s.x=readFloat(group+QStringLiteral("x"),s.x,-400,400);
        s.y=readFloat(group+QStringLiteral("y"),s.y,-240,240);
        s.width=readFloat(group+QStringLiteral("width"),s.width,.1f,4);
        s.height=readFloat(group+QStringLiteral("height"),s.height,.1f,4);
        s.radius=readFloat(group+QStringLiteral("radius"),s.radius,0,80);
        s.softness=readFloat(group+QStringLiteral("softness"),s.softness,0,40);
        s.opacity=readFloat(group+QStringLiteral("opacity"),s.opacity,0,1);
    }
    for(unsigned i=0;i<8;++i) {
        const auto group=QStringLiteral("FileSelect/quest/")+QString::number(i)+QStringLiteral("/");
        auto& p=i<2?file_layout.quest_stones[i]:i==2?file_layout.quest_description:i==3?file_layout.randomizer_prompt:i==4?file_layout.join_prompt:i==5?file_layout.profile_join_prompt:i==6?file_layout.host_prompt:file_layout.player_count;
        // First use aligns Join above the user's existing Randomizer prompt;
        // subsequently its own saved pose remains independent.
        if(i==4)p=file_layout.randomizer_prompt;
        p={readFloat(group+QStringLiteral("x"),p.x,-400,400),
           readFloat(group+QStringLiteral("y"),p.y,-240,240),
           readFloat(group+QStringLiteral("scale"),p.scale,.1f,4)};
    }
    for(unsigned i=0;i<OOT3D::FileSelect::Count;++i) {
        const auto group=QStringLiteral("FileSelect/parts/")+QString::number(i)+QStringLiteral("/");
        file_layout.parts[i]={readFloat(group+QStringLiteral("x"),0,-800,800),
            readFloat(group+QStringLiteral("y"),0,-480,480),
            readFloat(group+QStringLiteral("scale"),1,.1f,4)};
    }
    for(unsigned i=0;i<file_layout.prompts.size();++i) {
        const auto group=QStringLiteral("FileSelect/")+QString::number(i)+QStringLiteral("/");
        auto& p=file_layout.prompts[i];
        p.x=readFloat(group+QStringLiteral("x"),p.x,-400,400);
        p.y=readFloat(group+QStringLiteral("y"),p.y,-240,240);
        p.scale=readFloat(group+QStringLiteral("scale"),p.scale,.1f,4);
    }
    // New relative anchors start aligned to the saved Select/Back prompts.
    // Old offsets were measured from a different fixed screen location.
    for(unsigned i=0;i<file_layout.name_prompts.size();++i) {
        const auto group=QStringLiteral("FileSelect/name_entry/prompt_offsets/")+QString::number(i)+QStringLiteral("/");
        file_layout.name_prompts[i]={readFloat(group+QStringLiteral("x"),0,-400,400),
            readFloat(group+QStringLiteral("y"),0,-240,240),
            readFloat(group+QStringLiteral("scale"),1,.1f,4)};
    }
    for(unsigned i=0;i<OOT3D::FileSelect::NameCount;++i) {
        const auto group=QStringLiteral("FileSelect/name_entry/")+QString::number(i)+QStringLiteral("/");
        file_layout.name_parts[i]={readFloat(group+QStringLiteral("x"),0,-400,400),
            readFloat(group+QStringLiteral("y"),0,-240,240),
            readFloat(group+QStringLiteral("scale"),1,.1f,4)};
    }
    {
        file_layout.name_box_edge_fade=readFloat(QStringLiteral("FileSelect/name_entry/edge_fade"),48,0,148);
        const auto group=QStringLiteral("FileSelect/name_entry/shadow/");
        auto& s=file_layout.keyboard_shadow;
        s.enabled=settings.value(group+QStringLiteral("enabled"),s.enabled).toBool();
        s.opacity=readFloat(group+QStringLiteral("opacity"),s.opacity,0,1);
        s.softness=readFloat(group+QStringLiteral("softness"),s.softness,0,40);
        s.spread=readFloat(group+QStringLiteral("spread"),s.spread,-20,40);
        s.padding_top=readFloat(group+QStringLiteral("padding_top"),s.padding_top,-240,400);
        s.padding_left=readFloat(group+QStringLiteral("padding_left"),s.padding_left,-240,400);
        s.padding_bottom=readFloat(group+QStringLiteral("padding_bottom"),s.padding_bottom,-240,400);
        s.padding_right=readFloat(group+QStringLiteral("padding_right"),s.padding_right,-240,400);
        s.x=readFloat(group+QStringLiteral("x"),s.x,-80,80);
        s.y=readFloat(group+QStringLiteral("y"),s.y,-80,80);
    }
    {
        const auto group=QStringLiteral("FileSelect/name_entry/custom/");
        auto& k=file_layout.keyboard;
        k.enabled=settings.value(group+QStringLiteral("enabled"),k.enabled).toBool();
        k.spacing_x=readFloat(group+QStringLiteral("spacing_x"),k.spacing_x,-10,24);
        k.spacing_y=readFloat(group+QStringLiteral("spacing_y"),k.spacing_y,-10,24);
        k.font_scale=readFloat(group+QStringLiteral("font_scale"),k.font_scale,.4f,2);
        k.selected_grow=settings.value(group+QStringLiteral("selected_grow"),k.selected_grow).toBool();
        k.selected_growth=readFloat(group+QStringLiteral("selected_growth"),k.selected_growth,0,1);
        k.selected_growth_seconds=readFloat(group+QStringLiteral("selected_growth_seconds"),k.selected_growth_seconds,0,.5f);
        k.cursor_x=readFloat(group+QStringLiteral("cursor_x"),k.cursor_x,-32,32);
        k.cursor_y=readFloat(group+QStringLiteral("cursor_y"),k.cursor_y,-32,32);
    }
    {
        const auto group=QStringLiteral("FileSelect/vignette/");
        auto& v=file_layout.vignette;
        v.enabled=settings.value(group+QStringLiteral("enabled"),v.enabled).toBool();
        v.strength=readFloat(group+QStringLiteral("strength"),v.strength,0,1);
        v.bottom_right_boost=readFloat(group+QStringLiteral("bottom_right_boost"),v.bottom_right_boost,0,4);
        v.width=readFloat(group+QStringLiteral("width"),v.width,.05f,1);
        v.height=readFloat(group+QStringLiteral("height"),v.height,.05f,1);
        v.softness=readFloat(group+QStringLiteral("softness"),v.softness,.05f,1);
    }
    {
        const auto group=QStringLiteral("FileSelect/particles/");
        auto& p=file_layout.particles;
        p.enabled=settings.value(group+QStringLiteral("enabled"),p.enabled).toBool();
        p.density=std::clamp(settings.value(group+QStringLiteral("density"),p.density).toInt(),0,64);
        p.glow=readFloat(group+QStringLiteral("glow"),p.glow,0,2);
        p.size=readFloat(group+QStringLiteral("size"),p.size,.25f,3);
        p.speed=readFloat(group+QStringLiteral("speed"),p.speed,0,3);
        p.light_strength=readFloat(group+QStringLiteral("light_strength"),p.light_strength,0,1);
        p.light_radius=readFloat(group+QStringLiteral("light_radius"),p.light_radius,.25f,3);
        p.spin=readFloat(group+QStringLiteral("spin"),p.spin,0,3);
        p.variations=settings.value(group+QStringLiteral("variations"),p.variations).toBool();
    }
    OOT3D::FileSelect::SetLayout(file_layout,false);
    OOT3D::Ocarina::Layout ocarina_layout;
    for(unsigned i=0;i<OOT3D::Ocarina::Count;++i) {
        const auto group=QStringLiteral("Ocarina/")+QString::fromLatin1(OOT3D::Ocarina::Names[i])+QStringLiteral("/");
        auto& p=ocarina_layout[i];
        p.x=readFloat(group+QStringLiteral("x"),p.x,-400,400);
        p.y=readFloat(group+QStringLiteral("y"),p.y,-240,240);
        p.scale=readFloat(group+QStringLiteral("scale"),p.scale,.1f,4);
    }
    ocarina_layout.panel.right=readFloat(QStringLiteral("Ocarina/panel/right"),320,0,800);
    ocarina_layout.panel.opacity=readFloat(QStringLiteral("Ocarina/panel/opacity"),1,0,1);
    ocarina_layout.panel.border=readFloat(QStringLiteral("Ocarina/panel/border"),5,0,32);
    ocarina_layout.bottom_panels=settings.value(QStringLiteral("Ocarina/bottom_panels"),false).toBool();
    ocarina_layout.two_columns=settings.value(QStringLiteral("Ocarina/stones/two_columns"),false).toBool();
    ocarina_layout.row_spacing=readFloat(QStringLiteral("Ocarina/stones/row_spacing"),0,-40,200);
    ocarina_layout.column_spacing=readFloat(QStringLiteral("Ocarina/stones/column_spacing"),0,-68,200);
    ocarina_layout.stone_size=readFloat(QStringLiteral("Ocarina/stones/size"),1,.1f,4);
    ocarina_layout.prompt_vignette.enabled=settings.value(QStringLiteral("Ocarina/prompt_vignette/enabled"),true).toBool();
    ocarina_layout.prompt_vignette.strength=readFloat(QStringLiteral("Ocarina/prompt_vignette/strength"),.55f,0,1);
    ocarina_layout.prompt_vignette.width=readFloat(QStringLiteral("Ocarina/prompt_vignette/width"),128,8,600);
    ocarina_layout.prompt_vignette.height=readFloat(QStringLiteral("Ocarina/prompt_vignette/height"),72,8,240);
    ocarina_layout.prompt_vignette.softness=readFloat(QStringLiteral("Ocarina/prompt_vignette/softness"),.9f,.05f,1);
    ocarina_layout.prompt_vignette.x=readFloat(QStringLiteral("Ocarina/prompt_vignette/x"),0,-400,400);
    ocarina_layout.prompt_vignette.y=readFloat(QStringLiteral("Ocarina/prompt_vignette/y"),0,-240,240);
    OOT3D::Ocarina::SetLayout(ocarina_layout,false);
}

inline void LoadTitle(QSettings& settings) {
    constexpr std::array pose_names{"logo", "copyright", "press_start", "press_start_extra"};
    auto title_layout = OOT3D::TitleScreen::DefaultLayout;
    for (unsigned i = 0; i < title_layout.size(); ++i) {
        settings.beginGroup(QStringLiteral("TitleScreen/") + QString::fromLatin1(pose_names[i]));
        const auto read = [&](const char* key, float fallback, float low, float high) {
            bool ok = false;
            const float value = settings.value(QString::fromLatin1(key), fallback).toFloat(&ok);
            return ok && std::isfinite(value) ? std::clamp(value, low, high) : fallback;
        };
        title_layout[i] = {read("x", title_layout[i].x, -400, 400),
                           read("y", title_layout[i].y, -240, 240),
                           read("scale", title_layout[i].scale, .1f, 3)};
        if(i==3) {
            title_layout.text_color={read("color_r",1,0,1),read("color_g",1,0,1),read("color_b",1,0,1)};
            title_layout.letter_spacing=read("letter_spacing",2,-4,12);
        }
        settings.endGroup();
    }
    OOT3D::TitleScreen::SetLayout(title_layout, false);
}

inline void LoadDPad(QSettings& settings) {
    auto dpad_layout=OOT3D::HUDDefaults::DPadLayout();
    dpad_layout.enabled=settings.value(QStringLiteral("HUD/dpad/enabled"),true).toBool();
    dpad_layout.navi_pulse_speed=settings.value(QStringLiteral("HUD/dpad/navi_pulse_speed"),1.f).toFloat();
    const auto read_dpad_pose=[&](const QString& name,OOT3D::DPad::Pose& pose) {
        settings.beginGroup(QStringLiteral("HUD/dpad/")+name);
        const auto read=[&](const char* key,float fallback,float low,float high) {
            bool ok=false;const float v=settings.value(QString::fromLatin1(key),fallback).toFloat(&ok);
            return ok && std::isfinite(v)?std::clamp(v,low,high):fallback;
        };
        pose={read("x",pose.x,-400,400),read("y",pose.y,-240,240),
              read("scale_x",pose.scale_x,.1f,4),read("scale_y",pose.scale_y,.1f,4)};
        settings.endGroup();
    };
    read_dpad_pose(QStringLiteral("group"),dpad_layout.group);
    for(unsigned i=0;i<OOT3D::DPad::ElementCount;++i)
        read_dpad_pose(QString::fromLatin1(OOT3D::DPad::Names[i]),dpad_layout.icons[i]);
    OOT3D::DPad::SetLayout(dpad_layout,false);
}
} // namespace OOT3D::AuthoredScreenConfig
