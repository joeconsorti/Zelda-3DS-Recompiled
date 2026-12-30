// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdint>
#include <span>
#include "oot3d/orbit_camera.h"
#include "oot3d/dpad_input.h"
#include "oot3d/item_equip_input.h"
#include "oot3d/item_use_input.h"
#include "oot3d/roll_dash.h"
#include "oot3d/swim_burst.h"
#include "oot3d/arrow_cycle.h"
#include "oot3d/qol_hooks.h"
#include "oot3d/difficulty_hooks.h"
#include "oot3d/actor_draw_distance.h"
#include "oot3d/ocarina_input.h"
#include "oot3d/dialogue_camera.h"
#include "oot3d/heart_pulse.h"
#include "oot3d/rumble_hooks.h"

#include "oot3d/title_hooks.h"
#include "oot3d/hud_hooks.h"
#include "oot3d/pause_menu.h"
#include "oot3d/pause_framerate.h"
#include "oot3d/pause_description.h"
#include "oot3d/ocarina.h"
#include "oot3d/pause_header.h"
#include "oot3d/file_select.h"
#include "oot3d/master_quest.h"
#include "oot3d/file_select_timing.h"
#include "oot3d/boss_challenge.h"
#include "oot3d/death_menu.h"
#include "oot3d/screen_model_hooks.h"
#include "oot3d/music.h"
#include "oot3d/prices.h"
#include "oot3d/minimap_control.h"

namespace saria::port {
inline unsigned plusInstruction(unsigned pc,unsigned word){
    using namespace OOT3D;
    // Native sun projection is complete at this visibility-result load.
    if(pc==0x2d98dc && word==0xe5910024)return 0xeffff605;
    // Actor_DrawAll loads projected W immediately before its clip tests.
    if(pc==0x461a00 && word==0xedd40a3e)return 0xeffff604;
    for(auto patch:{MasterQuest::Instruction,MinimapControl::Instruction,FileSelectTiming::Instruction,
        BossChallenge::Instruction,DeathMenu::Instruction,FileSelect::Instruction,Ocarina::Instruction,
        PauseFramerate::Instruction,PauseDescription::Instruction,PauseHeader::Instruction,
        PauseMenu::Instruction,ScreenModels::Instruction,Music::Instruction,Prices::Instruction,
        HUD::Instruction,TitleScreen::Instruction,
        OrbitCamera::Instruction,Camera::Instruction,DialogueCamera::Instruction,
        DPad::Instruction,ItemUse::Instruction,ItemEquip::Instruction,RollDash::Instruction,
        SwimBurst::Instruction,ArrowCycle::Instruction,QOL::Instruction,Difficulty::Instruction,
        ActorDrawDistance::Instruction,Shops::Instruction,HeartPulse::Instruction,Rumble::Instruction}){
        unsigned result=patch(pc,word);
        if(result!=word)return result;
    }
    return word;
}
}
