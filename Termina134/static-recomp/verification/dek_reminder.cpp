// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic UI tree. No capture data or game assets needed.
#include <cassert>
#include <iostream>
#include "../mm_hud.hpp"
#include "../mm_overlay.hpp"
#include "../mm_pause.hpp"
using namespace saria;
using namespace saria::port;
int main(){
    Memory ram;
    PlusMemory m{ram};
    MmHud ui;
    Frame f;
    constexpr U layout=0x120000,parent=0x121000,child=0x122000,list=0x123000;
    constexpr U icon=0x124000,cross=0x125000,text=0x126000,geo=0x127000;
    auto name=[&](U n,const char* s){
        m.Write(n+0x10,n+0x400);
        memcpy(m.GetPointer(n+0x400),s,strlen(s)+1);
        m.Write(n+0xd4,0x41);
    };
    name(parent,"chat_alart");name(icon,"icon_chat00");name(cross,"icon_key_cross_g");name(text,"chat_text");
    m.Write(layout+0x170,parent);m.Write(layout+0x1a0,child);m.Write(parent+0x20,child);
    m.Write(child+0x154,list);m.Write(child+0x158,8);
    m.Write(list,icon);m.Write(list+4,cross);m.Write(list+8,text);
    m.Write(icon+0x24,0xffff); // Leaf pane without a linked group
    m.Write(icon+0x28,geo);m.Write(geo+4,6);
    auto fl=[&](U p,float v){m.Write(p,std::bit_cast<U>(v));};
    fl(geo+0x20,20);fl(geo+0x24,20);
    fl(icon+0xe0,1);fl(icon+0xf4,1);fl(icon+0xec,30);fl(icon+0xfc,10);
    ui.hud.frames.emplace_back();
    m.Write(layout+0x19c,4<<8);
    ui.reminder(m,layout,f);assert(!f.tatl && m.Read(cross+0xd4)==0x41);
    m.Write(layout+0x19c,2<<8);
    ui.reminder(m,layout,f);
    assert(f.tatl && f.tatlX==40 && f.tatlY==20 && f.tatlWidth==20 && f.tatlHeight==20);
    assert(m.Read(cross+0xd4)==0x40 && m.Read(text+0xd4)==0x40);
    ui.hud.End(m);assert(m.Read(cross+0xd4)==0x41 && m.Read(text+0xd4)==0x41);
    // Two quads share a draw. Only the reminder moves.
    auto quad=[&](float x,float y,float w,float h,float u){
        for(unsigned i:{0,1,2,1,2,3}){
            Vertex v{};v.position[0]=x+(i&1)*w;v.position[1]=y+(i>>1)*h;
            v.uv[0]=u;v.uv[1]=1;v.color[3]=0.625f;f.vertices.push_back(v);
        }
    };
    Draw d{};d.params.flags=2;d.params.model[0][0]=d.params.model[1][1]=d.params.projection[3][3]=1;
    d.params.width=512;d.params.height=256;d.count=12;
    quad(30,10,20,20,.25f);quad(180,210,40,20,336.f/512);f.draws.push_back(d);
    d.screen=1;d.first=12;d.count=6;d.params.width=256;d.params.height=128;
    quad(64,0,192,38,0);f.draws.push_back(d);
    d.first=18;d.params.width=d.params.height=512;
    quad(7,191,42,42,0);f.draws.push_back(d);
    MmOverlay::Layout view;view.touch=true;view.padRight={88,155,12};
    {
        auto saved=f;
        d.first=24;d.count=12;
        quad(271,7,42,42,0);quad(271,191,42,42,0);f.draws.push_back(d);
        view.shoulder[0]={40,115,14};view.shoulder[1]={380,136,13};
        MmOverlay::importViews(f);
        auto state=MmOverlay::compose(f,view);
        assert(state.gameplay && state.shoulderMask==3 && state.items==3);
        for(unsigned i=0;i<2;++i){
            const auto& draw=f.draws[f.draws.size()-2+i];
            assert(draw.marker==Frame::faceOverlay && draw.first==24+6*i);
            auto& matrix=draw.params.model;
            auto pos=view.shoulder[i];
            assert(std::abs(292*matrix[0][0]+matrix[0][3]-pos.x)<.001f);
            assert(std::abs((i?212:28)*matrix[1][1]+matrix[1][3]-pos.y)<.001f);
        }
        f=std::move(saved);
    }
    MmOverlay::importViews(f);
    auto quiet=f;quiet.tatl=false;
    auto off=quiet;auto noIcons=view;noIcons.touch=false;noIcons.touchControls=true;
    assert(!MmOverlay::compose(off,noIcons).items);
    auto hidden=quiet;auto withoutPad=view;withoutPad.padVisible=false;
    assert(!MmOverlay::compose(hidden,withoutPad).items);
    auto routed=MmOverlay::compose(quiet,view);
    assert(routed.gameplay && routed.items==1);
    const auto& inst=quiet.draws.back();
    assert(inst.marker==Frame::faceOverlay && inst.first==18 && inst.count==6 && inst.screen==0);
    const auto& model=inst.params.model;
    assert(std::abs(28*model[0][0]+model[0][3]-88)<.001f);
    assert(std::abs(212*model[1][1]+model[1][3]-155)<.001f);
    auto masks=f;masks.ownedForms=7;
    auto controls=view;controls.touchControls=true;
    auto result=MmOverlay::compose(masks,controls);
    assert(result.gameplay && result.items==1);
    for(U i=0;i<3;i++){
        const auto& draw=masks.draws[masks.draws.size()-4+i];
        const auto& q=masks.vertices[draw.first];
        assert(draw.marker==Frame::faceOverlay && q.uv[0]*512==i*42 && q.uv[1]*512==344);
    }
    auto stats=MmOverlay::compose(f,view);
    assert(stats.items==1);
    assert(stats.gameplay && stats.prompts==1);
    auto v=&f.vertices[f.draws[f.draws.size()-2].first];
    auto b=MmOverlay::bounds(v);
    assert(b.x==88 && b.y==167 && b.w==12 && b.h==12);
    assert(v->color[3]==.625f && v->uv[0]==.25f);
    assert(f.vertices[0].position[0]==0 && f.vertices[6].position[0]==180);
    MmPause pause;pause.present(m,f);
    std::array<U,4> button={16,16,0,0};
    pause.restoration(button);
    assert(!button[0] && !button[1] && pause.shortcut==touchSample(28,212,true));
    button={0,0,16,0};pause.restoration(button);
    assert(!pause.shortcut && !button[2]);
    button={0x2010,0x2010,0,0};pause.restoration(button);
    assert(button[1]==16 && !pause.shortcut);
    f.tatl=false;pause.present(m,f);
    button={16,0,0,0};pause.restoration(button);
    assert(!pause.shortcut);
    button={0,0,16,0};pause.restoration(button);
    assert(button[2]==16);
    button={16,16,0,0};pause.restoration(button);
    assert(button[0]==0 && pause.shortcut==touchSample(28,212,true));
    f.tatl=true;pause.present(m,f);
    button={16,0,0,0};pause.restoration(button);
    assert(pause.shortcut && !button[0]);
    button={0,0,16,0};pause.restoration(button);
    assert(!pause.shortcut && !button[2]);
    // The game queues Items while Play is still the current owner.
    // A lower-board fallback must never become a presented modal here.
    Frame transition;
    transition.pausePage=Frame::None;
    m.Write(MmPause::context,0x639ec4);
    m.Write(MmPause::context+8,0x301000);
    m.Write(MmPause::registry+4,0x301000);
    m.Write(MmPause::context+12,0);
    m.Write(MmPause::context+16,0x101);
    pause.target=0x311000;pause.fromPlay=true;
    pause.source=0x301000;pause.point=touchSample(213,224,true);
    pause.ready=pause.started=665;
    transition.gameplay=true;
    assert(pause.touch(m,0,665)==pause.point);
    assert(pause.present(m,transition));
    assert(pause.skipHiddenPulse() && pause.skipHiddenPulse() && !pause.skipHiddenPulse());
    for(unsigned i=666;i<671;++i)assert(!pause.touch(m,0,i));
    assert(!pause.present(m,transition) && !pause.skipHiddenPulse());
    assert(!pause.touch(m,0,671)); // no delayed replay
    assert(!pause.present(m,transition) && !pause.skipHiddenPulse());
    transition.gameplay=false;
    m.Write(MmPause::context+12,0x311000);
    for(unsigned frame=670;frame<=675;++frame){
        assert(pause.present(m,transition));
        assert(pause.skipHiddenPulse() && pause.skipHiddenPulse() && !pause.skipHiddenPulse());
    }
    m.Write(MmPause::context+12,0);pause.cancel();
    for(unsigned slot:{12,16,20,24}){
        // An incoming inventory page can own the manager before layout.
        m.Write(MmPause::registry+slot,0x311000+slot);
        m.Write(MmPause::context+8,0x311000+slot);
        assert(!pause.present(m,transition) && !pause.skipHiddenPulse());
    }
    m.Write(MmPause::context+8,0x311000+12);
    transition.pausePage=transition.dekPage=Frame::Items;
    assert(!pause.present(m,transition) && !pause.skipHiddenPulse());
    transition.pausePage=transition.dekPage=Frame::Modal;
    assert(!pause.present(m,transition));
    // Verify ownership, capture readiness gates and X edge handling on
    // the same retail field offsets used by the session.
    constexpr U play=0x301000,items=0x311010,manager=0x320000,game=0x330000;
    constexpr U player=0x350000,gpu=0x370000;
    m.Write(MmPause::context+4,manager);
    m.Write(manager+0x16c,game);m.Write(game+0x13c,4<<8);
    m.Write(gpu+0x184,1<<16);m.Write(0x66889c,gpu);
    m.Write(play,0x639e64);
    constexpr U notebook=0x311044;
    m.Write(notebook,0x63a3dc);
    m.Write(MmPause::context+12,notebook);
    assert(!pause.enteringNotebook(m,MmPause::context));
    m.Write(MmPause::context+8,play);
    assert(pause.enteringNotebook(m,MmPause::context));
    assert(!pause.enteringNotebook(m,MmPause::context+4));
    assert(pause.retiringHud(m,0x59b584) && !pause.retiringHud(m,0x59b580));
    assert(pause.present(m,Frame{}));
    assert(pause.skipHiddenPulse() && pause.skipHiddenPulse() && !pause.skipHiddenPulse());
    m.Write(MmPause::context+8,notebook);
    m.Write(MmPause::context+12,0);
    assert(!pause.present(m,Frame{}) && !pause.retiringHud(m,0x59b584));
    m.Write(MmPause::context+8,play);
    m.Write(MmPause::context+12,items);
    MmPause menu;menu.gameplay=true;menu.source=play;menu.fromPlay=true;menu.target=items;
    assert(menu.captureOwner(m,MmPause::context)==game);
    m.Write(gpu+0x184,4<<16);
    assert(!menu.captureOwner(m,MmPause::context));
    m.Write(MmPause::context+8,items);m.Write(MmPause::context+12,play);
    assert(!menu.returning(m,MmPause::context));
    menu.shown=Frame::Items;
    assert(menu.returning(m,MmPause::context));
    m.Write(MmPause::context+8,play);m.Write(MmPause::context+12,0);
    menu.cancel();menu.shown=0;
    m.Write(game+0x20dc,player);m.Write(game+0x4ac,player);
    m.Write(player,0x20000);m.Write(player+0x1fc,4<<24);
    m.Write(player+0x94,0x81);m.Write(player+0xe14,0x1fc924);
    auto input=[&](U held,U press,U release=0){
        std::array<U,4> keys={held,press,release,0};
        menu.filter(m,keys,800);return keys;
    };
    m.Write(items,0x639ee4);
    menu.owner=game;menu.remembered=Frame::Items;
    assert(input(8,8)[1]==0 && menu.dispatchStart);
    assert(!menu.touch(m,0,800));
    menu.dispatch(m,MmPause::context);
    assert(m.Read(MmPause::context+12)==items);
    m.Write(MmPause::context+8,items);m.Write(MmPause::context+12,0);
    m.Write(items+0x9c,2u<<24);
    menu.gameplay=false;menu.shown=Frame::Items;
    input(0,0,8);
    assert(input(2,2)[1]==0 && menu.dispatchStart);
    menu.dispatch(m,MmPause::context);
    assert(m.Read(MmPause::context+12)==play);
    input(0,0,2);
    m.Write(MmPause::context+12,0);
    m.Write(items+0x9c,3u<<24);
    assert(input(2,2)[1]==2 && !menu.dispatchStart);
    input(0,0,2);
    m.Write(MmPause::context+8,play);
    menu.gameplay=true;menu.shown=0;
    constexpr U X=0x400;
    assert(input(X,X)[1]==X);
    MmPause::manualJump=true;
    for(U flags:{1u,128u,0x8000000u,0x800000u,0x100000u}){
        m.Write(player+0x11db0,flags);
        assert(input(X,X)[1]==X && m.Read(player+0x68)==0);
    }
    m.Write(player+0x11db0,0);
    assert(input(X,X)[1]==0 && m.Read(player+0x94)==0x81);
    assert(m.Read(player+0x68)==0);
    assert(!menu.takeJump(m,player+4,game));
    assert(menu.takeJump(m,player,game) && !menu.takeJump(m,player,game));
    m.Write(player+0x68,0);m.Write(player+0x94,0x81);
    assert(input(X,0)[0]==0 && m.Read(player+0x68)==0);
    assert(input(0,0,X)[2]==0);
    m.Write(player+0xe14,0x231e00);
    assert(input(X,X)[1]==0 && m.Read(player+0x94)==0x81);
    assert(menu.takeJump(m,player,game));
    assert(input(X,0)[0]==0 && !menu.takeJump(m,player,game));
    m.Write(player+0xe14,0x1e1260);
    m.Write(player+0x94,0);
    m.Write(player+0x11e30,std::bit_cast<U>(5.5f));
    menu.launch(m,player,game);
    m.Write(player+0x11e30,std::bit_cast<U>(5.433333f));
    menu.carry(m,player,game);
    assert(m.Read(player+0x11e30)==std::bit_cast<U>(5.5f));
    m.Write(player+0x94,8);
    m.Write(player+0x11e30,std::bit_cast<U>(5.433333f));
    menu.carry(m,player,game);
    assert(menu.momentum==0 && m.Read(player+0x11e30)==std::bit_cast<U>(5.433333f));
    std::cout<<"Jump ownership, capture validation, held X, idle and running launches passed\n";
    std::cout<<"Tatl layout, restoration, isolation input priority, six hidden frames, four inventory owners and routed pages passed\n";
}
