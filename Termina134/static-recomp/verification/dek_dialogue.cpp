// SPDX-License-Identifier: GPL-2.0-or-later
// Asset-free tree with real message layout offsets and a separate choice branch.
#include <cassert>
#include <iostream>
#include "../mm_hud.hpp"
using namespace saria;
using namespace saria::port;
int main(){
    Memory ram;
    MmHud::UiMemory m{{ram}};
    MmHud ui;
    constexpr U window=0x301000,root=window+8,all=0x302000,plate=0x303000,
        front=0x304000,text=0x305000,wait=0x306000,face=0x307000,arrow=0x308000,
        owner=0x309000,play=0x310000,menu=0x320000;
    auto put=[&](U a,float v){m.Write(a,std::bit_cast<U>(v));};
    auto expect=[&](U a,float v){assert(std::abs(std::bit_cast<float>(*m.Read(a))-v)<.001f);};
    auto resource=[&](U layout,const char* name){
        m.Write(layout+4,layout+0x800);m.Write(layout+0x818,layout+0x900);
        std::strcpy(reinterpret_cast<char*>(m.GetPointer(layout+0x900)),name);
    };
    auto node=[&](U n,const char* name,std::initializer_list<U> children){
        m.Write(n+0x10,n+0x500);std::strcpy(reinterpret_cast<char*>(m.GetPointer(n+0x500)),name);
        m.Write(n+0x14,n+0x600);m.Write(n+0x18,children.size());
        m.Write(n+0xd4,1);put(n+0x98,1);put(n+0x9c,1);put(n+0x134,1);
        U a=n+0x600;
        for(U c:children){m.Write(a,c);m.Write(c+8,n);a+=4;}
    };
    resource(window,"MessageWindow");
    node(root,"root",{all});node(all,"all",{front,text,plate});
    node(front,"front",{wait,arrow});node(plate,"plate",{});node(text,"text",{});
    node(wait,"waitIcon",{face});node(face,"e_waitIcon",{});node(arrow,"branchArrow",{});
    put(wait+0x8c,170);put(wait+0x90,5);put(arrow+0x8c,33);
    m.Write(0x6b372c,window);assert(!m.Read(0x6b3724));
    m.Write(0x11661c,0x6b3700);m.Write(0x1c5080,0x6b3700);
    m.Write(0x1c5074,0xe59f0004);m.Write(0x1c5078,0xe8bd8070);
    assert(m.managerMatches() && m.Read(0x6b3724)==window && ram.get(0x6b3724)==0);
    m.Write(window+0x310,face);m.Write(window+0x444,play);
    m.Write(window+0x3dc,4);m.Write(window+0x3f4,0xc01);m.Write(play+0x148,0x24);
    applyDekProfile();
    auto show=[&](float scale,float x,float y){
        ui.beginMessage(ram,window);
        expect(all+0x8c,x);expect(all+0x90,y);expect(all+0x98,scale);expect(all+0x9c,scale);
        expect(plate+0x98,1.09);expect(text+0x98,1);expect(arrow+0x8c,33);
    };
    auto close=[&]{
        ui.endMessage(ram,window);
        expect(all+0x8c,0);expect(all+0x90,0);expect(all+0x98,1);expect(all+0x9c,1);
        expect(plate+0x98,1);expect(wait+0x8c,170);expect(wait+0x90,5);
        assert(ui.balanced());
    };
    ui.menuTicks=12;
    show(.81,0,-5.4);expect(wait+0x8c,-3.1);expect(wait+0x90,43.6);close();
    assert(ui.message.advance.armed);
    ui.menuTicks+=3;show(.81,0,-5.4);close();
    m.Write(window+0x404,1);m.Write(window+0x3dc,3);
    ++ui.menuTicks;show(.81,0,-5.4);close();
    assert(ui.message.advance.retained);
    ui.menuTicks+=10;show(.81,0,-5.4);close();
    assert(!ui.message.advance.retained);
    DialogueOptions::set(90,-8);
    applyDekProfile();DialogueOptions::apply();
    show(.729,0,-13.4);close();
    DialogueOptions::set(999,-999);show(.891,0,-25.4);close();
    ui.preview.owner=owner;ui.preview.page=menu;m.Write(owner+0x16c,play);
    m.Write(window+0x3f4,0x1703);show(.62,73.1,-6);close();
    ui.preview.gear=true;
    m.Write(window+0x3f4,0x1710);show(.62,73.1,-6);close();
    m.Write(window+0x444,play+4);show(.891,0,-25.4);close();
    m.Write(window+0x444,play);ui.preview.gear=false;ui.preview.page=0;
    auto& g=ui.give;g.panel=menu;g.owner=owner;g.routed={menu};
    m.Write(owner+0x28,menu);resource(menu,"MenuItemPresen");
    g.frame[MM3D::NativeItemPresent::Description]={69,.6,.70};
    show(.70,69,.6);close();
    g.mask_menu=true;resource(menu,"MenuMaskPresen");
    g.frame[MM3D::NativeItemPresent::Description]={80.6,5.6,.63};
    show(.63,80.6,5.6);close();
    g.panel=0;
    constexpr U mapOwner=0x330000,controller=0x340000;
    auto& map=ui.map;map.valid=map.dungeon=true;map.owner=mapOwner;
    map.controller=controller;
    m.Write(controller+4,owner);m.Write(controller+8,mapOwner);
    m.Write(mapOwner+0x18,menu);resource(menu,"MenuMapDungeon");
    map.frame[MM3D::DungeonMap::Description]={68,11,.67};
    for(U id=0x17ac;id<=0x17b2;++id){
        m.Write(window+0x3f4,id);show(.67,68,11);close();
        assert(map.description_layout==window);
    }
    // Soaring reuses the map layout but must not take the dungeon pose.
    m.Write(mapOwner+0x78c,1u<<16);show(.891,0,-25.4);close();
    map.valid=false;
    resource(menu,"ReturnToStart");m.Write(window+0x3f4,0x1b8a);
    m.Write(window+0x3dc,9);assert(MmHud::resetChoice(ram));
    m.Write(window+0x3f4,0xc01);assert(!MmHud::resetChoice(ram));
    m.Write(window+0x3f4,0x1b8a);m.Write(window+0x3dc,3);
    assert(!MmHud::resetChoice(ram));
    auto& reset=ui.resetMenu;reset.panel=menu;
    constexpr U manager=0x350000,top=0x351000,bottom=0x352000,back=0x353000,
        backdrop=0x354000,group=0x355000,first=0x356000;
    m.Write(manager+20,top);m.Write(manager+28,bottom);
    m.Write(manager+12,back);m.Write(manager+24,backdrop);
    m.Write(bottom+4,menu);m.Write(bottom+0x804,1);m.Write(bottom+0x844,1);
    node(menu+8,"root",{group});node(group,"all",{});
    const char* parts[]={"item_set_pos_g","item_panel_g","right_base_g",
        "under_set_icon_g","under_set_panel_g","lost_item_base_bin00","lost_item_base_bin01",
        "lost_item_base_bin02","lost_item_base_bin03","lost_item_base_bin04",
        "lost_item_base_bin05","lost_item_base_bin06","lost_item_base_bow"};
    for(U i=0;i<std::size(parts);++i){
        U child=first+0x1000*i;node(child,parts[i],{});
        m.Write(child+8,group);m.Write(child+0x24,0xffff);m.Write(group+0x600+4*i,child);
    }
    // The incomplete layout must leave both queues and dialogue alone.
    m.Write(group+0x18,12);reset.Pass(m,manager,4);
    assert(!reset.routed && m.Read(bottom+0x844)==1 && m.Read(top+0x844)==0);
    show(.891,0,-25.4);close();
    m.Write(group+0x18,13);
    // Same live grid and queues after accepting the Song of Time.
    reset.Pass(m,manager,4,false);
    assert(!reset.routed && !reset.panel && m.Read(bottom+0x844)==1 && m.Read(top+0x844)==0);
    reset.Pass(m,manager,4);
    assert(reset.routed && m.Read(bottom+0x844)==0 && m.Read(top+0x844)==1);
    assert(m.Read(top+4+15*0x80)==menu);
    reset.Pass(m,manager,3);reset.Begin(m,menu);
    expect(first+0xec,-13.5);expect(first+0xfc,37.6);
    reset.End(m);expect(first+0xec,0);expect(first+0xfc,0);
    show(.67,94.3,0);close();
    reset.Pass(m,manager,4);assert(!reset.routed);
    DialogueOptions::set(100,0);
    m.Write(window+0x3f4,0xc01);show(.81,0,-5.4);close();
    puts("Dialogue plate, arrow, stable advance, page spring, item, gear, gift, mask, dungeon, Soaring exclusion, reset confirmation and restoration passed");
}
