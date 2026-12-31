// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/plus_memory.hpp"
#include "mm_dialogue_options.hpp"
#include "port/reveal_clock.hpp"
#include "mm3d/player_hud.h"
#include "mm3d/song_reset.h"
#include "mm3d/native_notebook.h"
#include "port/frame.hpp"
#include "mm3d/native_file_select.h"
#include "mm3d/menu_tabs.h"
#include "mm3d/item_preview.h"
#include "mm3d/menu_help.h"
#include "mm3d/options_menu.h"
#include "mm3d/file_select_prompt.h"

namespace saria::port {
// Retain the game's original layout tree. DekUI applies changes just
// around the draw that consumes it, including all localized children.
#include "mm_dek_profile.inc"
struct MmHud {
    MM3D::NativeStartup::Hook startup;
    bool titleLogoSubmitted{};
    MM3D::NativeStartup::PressHook press;
    MM3D::NativeStartup::LoadingIconHook loading;
    MM3D::FileSelectPrompt::Hook filePrompt;
    MM3D::NativeNotebook::Hook book;
    RevealClock reveal;
    std::int64_t menuTicks{};
    MM3D::NativeFileSelect::Hook files;
    MM3D::NativeInventory::Hook inventory;
    MM3D::ItemPreview::Hook preview;
    MM3D::MenuTabs::Hook tabs;
    MM3D::MenuHelp::Hook help;
    MM3D::ItemsMapPrompt::Hook arrow;
    MM3D::DungeonMap::Hook map;
    MM3D::OptionsMenu::Hook options;
    MM3D::SongList::Hook song;
    MM3D::SongReset::Hook resetMenu;
    bool rewindAccepted{},wasResetChoice{};
    MM3D::OcarinaPrompt::Hook instrument;
    MM3D::NativeItemPresent::Hook give;
    // Translate only the DekUI reads of the verified manager accessor and
    // message_window field. No writes to instructions or global pointers.
    // US 1.1 materializes MessageMgr at 0x6b3700 in two literal pools.
    struct UiMemory : PlusMemory {
        bool managerMatches()const{
            return PlusMemory::Read(0x11661c)==0x6b3700 &&
                   PlusMemory::Read(0x1c5080)==0x6b3700 &&
                   PlusMemory::Read(0x1c5074)==0xe59f0004 &&
                   PlusMemory::Read(0x1c5078)==0xe8bd8070;
        }
        std::optional<U> Read(U addr)const{
            switch(addr){
            case MM3D::NotebookPrompt::RegistryLiteral:return PlusMemory::Read(0x13acc0);
            case 0x1c527c:case 0x1c5280:return PlusMemory::Read(addr-0x208);
            case 0x1c5288:return managerMatches()?std::optional<U>{0x6b36f8}:std::nullopt;
            case 0x6b3724:return managerMatches()?PlusMemory::Read(0x6b372c):std::nullopt;
            default:return PlusMemory::Read(addr);
            }
        }
    };
    // The US file-start flow submits its normal worker and a second
    // controller prompt simultaneously. DekUI expects one PopupWindow.
    // Filter the discovery read only. Do not edit the game's input queue
    // or disconnect either window from its owner.
    struct FileMemory : UiMemory {
        U ignored{};
        std::optional<U> Read(U at)const{
            if(ignored && at==ignored+4)return {};
            return UiMemory::Read(at);
        }
    };
    static U filePopup(UiMemory& m,U manager){
        using namespace MM3D::NativeInventory;
        if(!Pointer(manager,32))return 0;
        const auto source=m.Read(manager+28).value_or(0);
        Hook::Buckets entries;
        Hook helper;
        if(!source || !helper.ReadQueue(m,source,entries))return 0;
        U front=0,back=0;
        bool files=false;
        for(const auto& bucket:entries)for(const U layout:bucket){
            if(LayoutNamed(m,layout,"FileSelect"))files=true;
            if(!LayoutNamed(m,layout,"PopupWindow"))continue;
            if(back || front==layout)return 0;
            if(!front){front=layout;continue;}
            // If neither or both have opened, the last queued instance
            // owns the front of the stack during its fade.
            const bool a=m.Read(front+0x174).value_or(0)&0xff00;
            const bool b=m.Read(layout+0x174).value_or(0)&0xff00;
            back=a&&!b?layout:front;
        }
        return files?back:0;
    }
    // Only the stable native Yes/No state accepts the reset controls.
    // Hide them during the in/out animation and subsequent inventory loss.
    static bool resetChoice(Memory& ram){
        UiMemory m{{ram}};
        const U window=m.Read(0x6b3724).value_or(0);
        return window && m.Mapped(window,0x3f8) && m.Read(window+0x3f4)==0x1b8a &&
               m.Read(window+0x3dc)==9;
    }
    U root(Memory& ram,U layout,U& sp){
        if(layout && (files.active || options.panel)){
            UiMemory m{{ram}};
            U result=filePrompt.Root(m,files,options,layout,sp,layout+8,true);
            if(result!=layout+8)sp=result;
            return result;
        }
        if(layout && book.active){
            UiMemory m{{ram}};
            U result=book.PromptRoot(m,layout,sp);
            if(result!=layout+8)sp=result;
            return result;
        }
        if(layout && instrument.pass==3 && layout==instrument.panel){
            UiMemory m{{ram}};
            U result=instrument.Root(m,layout,sp,true);
            if(result!=layout+8)sp=result;
            return result;
        }
        if(layout && song.pass==3 && layout==song.panel){
            UiMemory m{{ram}};
            U result=song.ShadowRoot(m,layout,sp);
            result=song.PanelRoot(m,layout,result,result==layout+8?sp:result);
            result=song.HeaderRoot(m,layout,result,result==layout+8?sp:result);
            if(result!=layout+8)sp=result;
            return result;
        }
        // The native offer panel draws its own help strip.
        if(layout && give.pass==3 && layout==give.panel)return layout+8;
        if(!layout || inventory.pass!=3 || layout!=inventory.panel)return layout+8;
        UiMemory m{{ram}};
        arrow.ResolveDescription(m,preview.owner,layout);
        U result=arrow.Root(m,inventory,layout,sp,layout+8,false);
        std::array<U,3> cards{};
        result=tabs.Root(m,inventory,layout,result==layout+8?sp:result,result,cards);
        help.source.ResolveDescription(m,preview.owner,layout);
        result=help.Root(m,inventory,layout,result==layout+8?sp:result,result);
        if(result!=layout+8)sp=result;
        return result;
    }
    void finishRoot(Memory& ram,U layout,U& sp){
        if(layout && (files.active || options.panel)){
            UiMemory m{{ram}};
            if(U saved=filePrompt.End(m))sp=saved;
            return;
        }
        if(layout && book.active){
            UiMemory m{{ram}};
            if(U saved=book.prompt_hook.End(m))sp=saved;
            return;
        }
        if(layout && instrument.pass==3 && layout==instrument.panel){
            UiMemory m{{ram}};
            if(U saved=instrument.End(m))sp=saved;
            return;
        }
        if(layout && song.pass==3 && layout==song.panel){
            UiMemory m{{ram}};
            if(U saved=song.header.scratch.End(m))sp=saved;
            if(U saved=song.backdrop.scratch.End(m))sp=saved;
            if(U saved=song.shadow_scratch.End(m))sp=saved;
            return;
        }
        if(layout && give.pass==3 && layout==give.panel)return;
        if(!layout || inventory.pass!=3 || layout!=inventory.panel)return;
        UiMemory m{{ram}};
        if(U saved=help.scratch.End(m))sp=saved;
        if(U saved=tabs.scratch.End(m))sp=saved;
        if(U saved=arrow.prompt.End(m))sp=saved;
    }
#ifndef __ANDROID__
    U debugPass{};
#endif
    // The empty-slot animation raises a MessageWindow before requesting
    // the host keyboard. The same window stays queued for a few frames
    // after the applet returns, even though the controller has moved on.
    bool openingName{};
    U nameWindow{};
    std::int64_t lastNameTick{-2};
    Frame::Page activePage=Frame::None;
    void pass(Memory& ram,Frame& frame,U manager,U screen){
        if(screen>5)return;
        UiMemory m{{ram}};
        if(screen==4 || screen==5){
            // The US page registry contains instances of the same layout
            // classes. Capture only the current owner, with full tree checks.
            const U owner=m.Read(0x72f5c4).value_or(0);
            auto page=[&](U n){return owner && m.Read(0x656b00+n)==owner;};
            if(screen==4){
                map.Capture(m,page(20)?owner:0,0x72f5bc);
                options.Capture(m,owner);
                // The notebook is owned by a nested controller rather than the page registry.
                // Capture it at the matched 0x5b416c routine and validate its layout on each pass.
                ++menuTicks;
                openingName=false;
                if(lastNameTick+1<menuTicks)nameWindow=0;
                // Match the US 1.1 controller used by ClassicStore::copyCompleted.
                if(owner && m.Read(owner)==0x63a570u){
                    const U slot=m.Read(owner+0x5c8).value_or(~0u);
                    const U used=m.Read(owner+0x5d8).value_or(~0u);
                    openingName=slot<3 && !(used & (0xffu<<(8*slot))) &&
                        ((m.Read(owner+0x5d0).value_or(0)>>16)&255)==1;
                }else nameWindow=0;
            }
            if(page(12))inventory.CaptureGear(m,owner);
            else inventory.Capture(m,(page(16)||page(24))?owner:0);
            if(inventory.gear)preview.EnterGear(m,owner,0x72f5bc);
            else preview.Enter(m,inventory.inventory_page?owner:0,0x72f5bc);
            activePage=inventory.gear?Frame::Gear:inventory.inventory_page?
                (page(16)?Frame::Items:Frame::Masks):Frame::None;
        }
        options.Pass(m,manager,screen);
        if(map.valid)map.Pass(m,manager,screen);
        // ReturnToStart stays alive to animate discarded items. Only the
        // interactive prompt belongs on the single-screen presentation.
        if(screen==4){
            const bool choice=resetChoice(ram);
            if(choice && !wasResetChoice)rewindAccepted=false;
            wasResetChoice=choice;
        }
        resetMenu.Pass(m,manager,screen,!rewindAccepted);
        song.Pass(m,manager,screen);
        // Prompt discovery validates the same relocated atlas literal as
        // Root. Both phases need the retail view of the registry.
        UiMemory promptMemory{{ram}};
        instrument.Pass(promptMemory,manager,screen);
#if !defined(__ANDROID__)
        if(screen==5 && getenv("MM_INSTRUMENT_TEST") && MM3D::OcarinaInput::instrument_open && menuTicks%12==0)
            printf("Instrument pass=%u panel=%x alpha=%.2f list=%x texture=%x\n",instrument.pass,
                instrument.panel,instrument.native_alpha,song.panel,instrument.texture);
#endif
        give.Pass(m,manager,screen);
        // MenuStartup exists several submissions before title_logo.cmb.
        // Let the normal pass clear its state, but do not transfer that
        // panel to the top queue without the verified logo skeleton.
        press.Pass(m,screen==5 && !titleLogoSubmitted ? 0u : manager,screen);
        if(screen==5)titleLogoSubmitted=false;
        if(screen==5)frame.startupPrompt=press.active;
        inventory.Pass(m,manager,screen);
        book.Pass(m,manager,screen,menuTicks*1000000/30);
        FileMemory fileView{m};
        // The prompt remains in the live queue after the file owner changes.
        // Check the queue itself even during entry and exit.
        if(screen==5)fileView.ignored=filePopup(m,manager);
        files.Pass(fileView,manager,screen,menuTicks*1000000/30);
#ifndef __ANDROID__
        if(screen==5 && fileView.ignored && getenv("MM_LAYOUT_AUDIT") && menuTicks%10==0)
            printf("File prompt %lld route=%s active=%u front=%x flags=%x back=%x flags=%x\n",
                static_cast<long long>(menuTicks),files.route_status,files.active,files.popup,
                m.Read(files.popup+0x174).value_or(0),fileView.ignored,m.Read(fileView.ignored+0x174).value_or(0));
#endif
        if(screen==5){
            if(book.active)frame.dekPage=book.schedule?Frame::Schedule:Frame::Notebook;
            else if(options.panel)frame.dekPage=Frame::Options;
            else if(resetMenu.routed)frame.dekPage=Frame::Modal;
            else if(song.panel)frame.dekPage=song.show_scarecrow?Frame::Songs:Frame::ShortSongs;
            else if(instrument.panel)frame.dekPage=Frame::Instrument;
            else if(give.panel && std::find(give.routed.begin(),give.routed.end(),give.panel)!=give.routed.end())
            {
                frame.dekPage=give.mask_menu?Frame::GiveMask:Frame::GiveItem;
                frame.offerOffset=give.transition_x;
            }
            else if(map.valid && (!map.dungeon || !map.routed.empty()))frame.dekPage=Frame::Map;
            else if(files.active && fileView.ignored && files.popup)frame.dekPage=Frame::FilePrompt;
            else if(files.active)frame.dekPage=files.detail_progress>.5f?Frame::Details:Frame::Files;
            else if(!inventory.routed.empty())frame.dekPage=activePage;
        }
    }
    // Mirror Project Restoration UiScheduleScreenUpdate. The retail
    // notebook masks physical Y, then merges the touch flags at +0x24.
    // Only queue edges for the live owner. Its own update at 5b48f0
    // consumes +0x1c, clears it and computes the pressed mask.
    void notebookInput(PlusMemory& m,U down)const{
        U owner=book.notebook_owner;
        if(!book.active || !owner || !(down&0xc00) ||
           m.Read(0x72f5c4)!=owner || m.Read(owner+(book.schedule?0x44:0x40))!=book.panel ||
           (m.Read(owner+0x14).value_or(~0u)&0xff00))return;
        U press=down&0xc00;
        if(!book.schedule && !MM3D::NotebookPrompt::EventMapButtonShown(m,owner))press&=~0x400u;
        if(auto old=m.Read(owner+0x1c);old && press)m.Write(owner+0x1c,*old|press);
    }
    MM3D::PlayerHud::Hook hud;
    MM3D::DialogueScale::Hook message;
    U clockPercent=100,dialoguePercent=100;
    U clockDraws{},messageDraws{};
    U activeLayout{},activeStack{};

    bool configure(Memory& ram,U clock,U dialogue){
        if(clock<50 || clock>100 || dialogue<50 || dialogue>100)return false;
        UiMemory m{{ram}};
        if(!m.managerMatches())return false;
        if(clock!=100 && (m.Read(0x1262bc)!=0xe3540000 || m.Read(0x1262c0)!=0x0a000003 ||
           m.Read(0x1262c8)!=0xe2842008 || m.Read(0x1262cc)!=0xe1a00005 ||
           m.Read(0x1262d0)!=0xeb003ab0 || m.Read(0x1262d4)!=0xe5860000 ||
           m.Read(0x1262d8)!=0xe8bd8070))return false;
        if(dialogue!=100 && (m.Read(0x161b54)!=0xe2840008 || m.Read(0x161b58)!=0xeb0060e8 ||
           m.Read(0x161b5c)!=0xe28dd008 || m.Read(0x161b60)!=0xecbd8b02))return false;
        if(m.Read(0x1267e8)!=0xe92d47f0 || m.Read(0x1267ec)!=0xe1a04000 ||
           m.Read(0x1267f0)!=0xe1a06002 || m.Read(0x1267f4)!=0xe1a07001)return false;
        applyDekProfile();
        DialogueOptions::apply();
        clockPercent=clock;
        dialoguePercent=dialogue;
        // v2 stores actual multipliers. The retail clock starts at 1x,
        // before applying the authored layout and display preference.
        auto& local=MM3D::HudAdjustments::elements[MM3D::HudAdjustments::Clock];
        local=local.load()*float(clock)*.01f;
        if(dialogue!=defaultDialoguePercent)MM3D::DialogueScale::scale=float(dialogue)*.01f;
        return true;
    }
    void reminder(PlusMemory& m,U layout,Frame& frame){
        // Project Restoration PlayHud::tatl_state. Verify both the named
        // attachment and the embedded layout before using the Rev 1 offset.
        using namespace MM3D::NativeInventory;
        const U parent=m.Read(layout+0x170).value_or(0);
        const U child=m.Read(layout+0x1a0).value_or(0);
        if(!Named(m,parent,"chat_alart") || !child || m.Read(parent+0x20)!=child)return;
        const auto state=m.Read(layout+0x19c);
        if(!state || ((*state>>8)&255)>=4)return;
        frame.tatl=true;
        const U list=m.Read(child+0x154).value_or(0),count=m.Read(child+0x158).value_or(0);
        if(!list || count!=8 || !m.Mapped(list,count*4))return;
        auto find=[&](const char* name){
            for(U i=0;i<count;i++){
                U node=m.Read(list+4*i).value_or(0);
                if(Named(m,node,name))return node;
            }
            return U(0);
        };
        U icon=find("icon_chat00"),cross=find("icon_key_cross_g"),text=find("chat_text");
        MM3D::PlayerHud::Bounds b;
        if(!icon || !cross || !text || !hud.Measure(m,icon,b))return;
        float w=b.right-b.left,h=b.bottom-b.top;
        if(!(w>0 && h>0 && w<=100 && h<=100))return;
        auto& writes=hud.frames.back();
        for(U node:{cross,text}){
            auto flags=m.Read(node+0xd4);
            if(!flags)continue;
            writes.push_back({node+0xd4,*flags,*flags&~1u});
            m.Write(node+0xd4,*flags&~1u);
        }
        frame.tatlX=(b.left+b.right)*.5f;frame.tatlY=(b.top+b.bottom)*.5f;
        frame.tatlWidth=w;frame.tatlHeight=h;
    }
    void begin(Memory& ram,U layout,U stack,Frame& frame){
        UiMemory m{{ram}};
        // Match the actual queued layout. The global message pointer can
        // already be null here. Save successes and errors use PopupWindow.
        if(layout && (openingName || nameWindow==layout) &&
           MM3D::NativeInventory::LayoutNamed(m,layout,"MessageWindow")){
            nameWindow=layout;
            lastNameTick=menuTicks;
            frame.namePrompt=true;
        }
        if(layout && m.Read(0x6b3724)==layout){
            auto& edits=message.indicator_draws.emplace_back();
            message.advance.Render(m,edits,layout,menuTicks*1000000/30);
        }
        if(map.valid)map.Begin(m,layout);
        if(resetMenu.routed)resetMenu.Begin(m,layout);
        if(song.panel)song.Begin(m,layout);
        if(give.panel){give.Begin(m,layout);give.BeginPromptPose(m,layout);}
        if(options.panel)options.Begin(m,layout);
        loading.Begin(m,layout);
        press.Begin(m,layout);
        inventory.Begin(m,layout);
        if(book.active)book.Begin(m,layout,true);
        files.Begin(m,layout);
        if(activeLayout || !layout)return;
        if(!MM3D::NativeInventory::LayoutNamed(m,layout,"Hud"))return;
        activeLayout=layout;
        activeStack=stack;
        hud.Begin(m,layout);
        if(hud.frames.empty())return;
        if(!hud.frames.back().empty())++clockDraws;
        // This is the handheld tilt diagram, separate from the reticle,
        // lock-on arrows and shooting frame. Scope the change to this draw.
        const U list=m.Read(layout+0x154).value_or(0),count=m.Read(layout+0x158).value_or(0);
        if(list && count<=512 && m.Mapped(list,4*count))for(U i=0;i<count;++i){
            const U node=m.Read(list+4*i).value_or(0);
            if(!node || !MM3D::NativeInventory::Named(m,node,"gyro_group"))continue;
            const auto flags=m.Read(node+0xd4);
            if(flags && (*flags&1)){
                hud.frames.back().push_back({node+0xd4,*flags,*flags&~1u});
                m.Write(node+0xd4,*flags&~1u);
            }
            break;
        }
        reminder(m,layout,frame);
    }
    void end(Memory& ram,U layout,U stack){
        // A null layout branches directly to STR. A nested call must
        // never pop an enclosing layout's saved widget transforms.
        UiMemory m{{ram}};
        if(layout){
            if(book.active)book.End(m);
            files.End(m);inventory.End(m);press.End(m);loading.End(m);
            if(options.panel)options.End(m);
            if(give.panel){give.EndPromptPose(m);give.End(m);}
            if(resetMenu.routed)resetMenu.End(m);
            if(song.panel)song.End(m);
            if(map.valid)map.End(m);
            if(!message.indicator_draws.empty() && m.Read(0x6b3724)==layout){
                message.indicator_draws.back().Restore(m);
                message.indicator_draws.pop_back();
            }
        }
        if(!activeLayout || stack!=activeStack || layout!=activeLayout)return;
        hud.End(m);
        activeLayout=activeStack=0;
    }
    void beginMessage(Memory& ram,U layout){

        UiMemory m{{ram}};
        const bool desc=preview.Description(m,layout);
        const auto* gift=(!desc && give.IsDescription(m,layout))?
            &give.frame[MM3D::NativeItemPresent::Description]:nullptr;
        const auto* dungeon=(!desc && !gift && map.valid && map.dungeon && map.IsDescription(m,layout))?
            &map.frame[MM3D::DungeonMap::Description]:nullptr;
        if(dungeon)map.RememberDescription(m,layout);
        const auto* reset=resetMenu.IsDescription(m,layout)?&resetMenu.frame[MM3D::SongReset::Description]:nullptr;
        message.Begin(m,layout,desc,desc&&preview.gear,reset?reset:gift?gift:dungeon,menuTicks*1000000/30);
        const auto& draw=message.frames.back();
        if(draw.widget)++messageDraws;
        if(RevealClock::mode.load() && draw.widget && !desc && !gift && !reset && !dungeon){
            // MessageWindow, reveal state 1, with matching live geometry.
            const U engine=layout+0x368,geo=m.Read(layout+0x364).value_or(0);
            if(geo && m.Mapped(geo,0x30c) && (m.Read(engine+0x50).value_or(0)&0xffff00ff)==1 &&
               !(m.Read(engine+0x58).value_or(~0u)&255) && (m.Read(geo+4).value_or(0)&65535)==3 &&
               m.Read(geo+0x308)==m.Read(engine+0x28) && m.Read(geo+0x300).value_or(~0u)<=512)
                reveal.update(m,engine+0x18,m.Read(layout+0x404).value_or(0),menuTicks,1.f/30);
            else reveal={};
        }
#ifndef __ANDROID__
        if(draw.widget && getenv("MM_MESSAGE_TEST") && (menuTicks%10)==0){
            const auto val=[&](U at){return std::bit_cast<float>(m.Read(at).value_or(0));};
            printf("Textbox tick=%lld layout=%x global=%x id=%x phase=%x y=%.2f scale=%.2f plate=%.2f indicator=%x x=%.2f y=%.2f\n",
                static_cast<long long>(menuTicks),layout,m.Read(0x6b3724).value_or(0),
                m.Read(layout+0x3f4).value_or(0),m.Read(layout+0x3dc).value_or(0),
                val(draw.widget+0x90),val(draw.widget+0x98),draw.plate?val(draw.plate+0x98):0.f,
                draw.indicator.node,draw.indicator.node?val(draw.indicator.node+0x8c):0.f,
                draw.indicator.node?val(draw.indicator.node+0x90):0.f);
        }
#endif
    }
    void endMessage(Memory& ram,U layout){

        UiMemory m{{ram}};
        message.End(m,layout);
    }
    bool balanced()const{return resetMenu.frames.empty() && instrument.scratch.frames.empty() && song.shadow_scratch.frames.empty() &&
        song.header.scratch.frames.empty() && song.backdrop.scratch.frames.empty() &&
        give.frames.empty() && press.frames.empty() && filePrompt.source.prompt.scratch.frames.empty() && book.frames.empty() && book.prompt_hook.frames.empty() && help.scratch.frames.empty() && arrow.prompt.scratch.frames.empty() && tabs.scratch.frames.empty() && files.frames.empty() && inventory.frames.empty() && !activeLayout && hud.frames.empty() && message.frames.empty() && message.indicator_draws.empty();}
};
}
