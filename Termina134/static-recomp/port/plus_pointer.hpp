// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "plus_sites.hpp"
#include "oot3d/android_pointer.h"
#include "oot3d/pause_input.h"
#include "oot3d/pause_prompts.h"

namespace saria::port {
inline auto currentMenu(){
    using namespace OOT3D;
    return AndroidPointer::ActiveMenu(AndroidPointer::menu_touch_enabled.load(),visible.load(),
        Ocarina::on_top.load(),FileSelect::on_top.load(),BossChallenge::on_top.load(),
        DeathMenu::on_top.load(),PauseMenu::on_top.load(),SaveMenu::on_top.load());
}
inline constexpr unsigned itemsPage=unsigned(OOT3D::AndroidPointer::Menu::Pause)|(1u<<8);
inline unsigned menuPage(){
    const auto menu=currentMenu();
    using namespace OOT3D;
    unsigned tag=unsigned(menu);
    if(menu==AndroidPointer::Menu::Pause)
        tag|=(unsigned(PauseMenu::item_page.load())<<8)|(unsigned(PauseMenu::gear_page.load())<<9)
             |(unsigned(PauseMenu::dungeon_page.load())<<10);
    if(menu==AndroidPointer::Menu::Save)tag|=unsigned(SaveMenu::input_page.load())<<8;
    return tag;
}
// The Android menu transform is centered on 16:9. Pass logical shoulder
// edges straight to MenuInput, regardless of the physical shoulder swap.
inline unsigned menuShoulder(unsigned page,int x,int y){
    using namespace OOT3D;
    if((page&255)!=unsigned(AndroidPointer::Menu::Pause) || x<0 || x>=427 || y<0 || y>=240)return 0;
    using Page=PausePrompts::Page;
    const auto active=(page&256)?Page::Items:(page&512)?Page::Gear:Page::Map;
    const int dir=PausePrompts::GetTabs().direction(active,x+.5f+200.f-120.f*16/9,y+.5f);
    return dir<0?PauseMenu::MenuInput::L:dir>0?PauseMenu::MenuInput::R:0;
}
// Resolve contacts against the layout actually published by the active hook.
inline std::optional<std::array<float,2>> menuPointer(int x,int y,float width=400.f){
    using namespace OOT3D;
    using AndroidPointer::Menu;
    if(x<0 || x>=width || y<0 || y>=240)return {};
    const float u=(x+.5f)/width,v=(y+.5f)/240.f;
    switch(currentMenu()){
    case Menu::Ocarina:return Ocarina::MapPointer(u,v,width,Ocarina::GetLayout());
    case Menu::FileSelect:return FileSelect::MapPointer(u,v,width);
    case Menu::BossChallenge:return BossChallenge::MapPointer(u,v,width);
    case Menu::Death:return DeathMenu::MapPointer(u,v,width);
    case Menu::Save:return SaveMenu::MapPointer(u,v,width,SaveMenu::GetFrameLayout(),SaveMenu::input_page.load());
    case Menu::Pause:return PauseMenu::MapPointer(u,v,width,PauseMenu::GetLayout(),
        PauseMenu::item_page.load(),PauseMenu::gear_page.load(),PauseMenu::dungeon_page.load(),
        PauseMenu::dungeon_floor_rows.load(),GroundJump::SlotEnabled());
    default:return {};
    }
}
inline bool menuClaimsControl(int u,int v){
    // Called only for contacts already inside a virtual control. File
    // select maps most of its canvas, including the stick and face buttons.
    // Elsewhere on the canvas normal file, quest and keyboard taps still work.
    if(currentMenu()==OOT3D::AndroidPointer::Menu::FileSelect)return false;
    if(menuShoulder(menuPage(),u,v))return true;
    if(OOT3D::MasterQuest::choosing.load())return true;
    return menuPointer(u,v,240.f*16/9).has_value();
}
}
