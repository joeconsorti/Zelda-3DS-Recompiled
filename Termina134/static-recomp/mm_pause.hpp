// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/plus_memory.hpp"
#include "port/controls.hpp"
#include "port/frame.hpp"
#include "mm_atlas.hpp"
#include <array>
#include <atomic>
#include <bit>

namespace saria::port {
// Start opens the remembered native page. All in-menu switches run
// inside DekUI MenuPageSwitch at the actual game manager update.
struct MmPause {
    static constexpr U context=0x72f5bc,registry=0x656b00;
    static constexpr U left=0x200,right=0x100;
    U consumed{},source{},target{},started{},ready{};
    bool closeRelease{},fromPlay{},gameplay{},openingContact{};
    U touchTab{};
    bool dispatchStart{};
    // Use the same page queue as the native tab switch. Only request
    // ordinary gameplay or an already live inventory, never a modal.
    bool canDispatch(const PlusMemory& m)const{
        if(!idle(m) || m.Read(context+8)!=source || !source || mapSpecial(m))return false;
        const U ui=m.Read(context+4).value_or(0);
        const U game=ui?m.Read(ui+0x16c).value_or(0):0;
        if(!game || !m.Mapped(game,0x11030) ||
           ((m.Read(game+0x13c).value_or(0)>>8)&255)!=4)return false;
        if(closeRelease){
            if(shown==Frame::Items || shown==Frame::Masks){
                const U state=m.Read(source+0x9c).value_or(0)>>24;
                return state==1 || state==2;
            }
            if(shown==Frame::Gear)return (m.Read(source+0x194).value_or(0)&255)==2;
            return shown==Frame::Map && m.Read(registry+20)==source;
        }
        if(!gameplay || !target || !fromPlay || m.Read(registry+4)!=source ||
           (m.Read(game+0xa78).value_or(~0u)>>16))return false;
        const U actor=m.Read(game+0x20dc).value_or(0);
        if(!actor || m.Read(game+0x4ac)!=actor ||
           (m.Read(actor).value_or(~0u)&0xffffff)!=0x020000 ||
           (m.Read(actor+0x11db0).value_or(~0u)&0x30100081) ||
           m.Read(actor+0xdfc)!=0)return false;
        return (target==m.Read(registry+16) && m.Read(target)==0x639ee4) ||
               (target==m.Read(registry+24) && m.Read(target)==0x639f94) ||
               (target==m.Read(registry+12) && m.Read(target)==0x63a290) ||
               (target==m.Read(registry+20) && m.Read(target)==0x639e04 &&
                !(m.Read(target+0x78c).value_or(~0u)&0xff0000));
    }
    void dispatch(PlusMemory m,U ctx){
        if(!dispatchStart || ctx!=context)return;
        dispatchStart=false;
        const U play=m.Read(registry+4).value_or(0);
        if(play && m.Read(play)==0x639e64 && canDispatch(m))
            m.Write(context+12,closeRelease?play:target);
    }
    Frame::Page remembered=Frame::Items;
    U owner{};
    std::atomic<U> tab{};
    U shown{};
    unsigned hiddenPulses{};
    bool skipHiddenPulse(){
        if(!hiddenPulses)return false;
        --hiddenPulses;
        return true;
    }

    static bool mapSpecial(const PlusMemory& m){
        auto page=m.Read(registry+20).value_or(0);
        return page && m.Read(context+8)==page && m.Read(page)==0x639e04 &&
               (m.Read(page+0x78c).value_or(~0u)&0xff0000);
    }
    bool present(const PlusMemory& m,const Frame& f){
        hiddenPulses=0;
        const bool tapped=openingContact;
        openingContact=false;
        // These transitions have already committed. Deliver the release and
        // next page without pacing a stale frame.
        if(!f.menu && !f.title && (returning(m,context) || enteringNotebook(m,context))){
            hiddenPulses=2;
            return true;
        }
        // Only suppress intermediates of a switch initiated by this
        // controller. Normal loading, cutscenes and unrelated modals keep
        // their upper display and never inherit a previous page or timer.
        if(pending() && !f.menu && !f.title && m.Read(context)==0x639ec4){
            const U current=m.Read(context+8).value_or(0);
            const U next=m.Read(context+12).value_or(0);
            const U play=m.Read(registry+4).value_or(0);
            // START becomes a native touch. The game commits it on release.
            // Only the first contact may bypass a wait before acknowledgement.
            // Never run ahead on a visible inventory frame.
            if(tapped && fromPlay && play && current==play && current==source &&
               !next && idle(m) && f.gameplay && !f.dekPage){
                hiddenPulses=2;
                return true;
            }
            if(current && (current==source || current==play || current==target) &&
               (!next || next==target || next==play) &&
               (!fromPlay || (current==play && next==target && !f.dekPage))){
                // Consume at most one game update's waits. The native page
                // transitions, callbacks and input polls still run in order.
                hiddenPulses=2;
                return true;
            }
        }
        gameplay=f.gameplay;tatl=f.tatl;
        songs=f.dekPage==Frame::Songs || f.dekPage==Frame::ShortSongs;
        instrument=f.dekPage==Frame::Instrument || songs;
        shown=(f.pauseTabs || f.pausePage==Frame::Map)?f.pausePage:Frame::None;
        if(f.menu || f.title){remembered=Frame::Items;owner=0;cancel();}
        if(f.pausePage && f.pausePage<=Frame::Map && idle(m) && !mapSpecial(m)){
            const U ui=m.Read(context+4).value_or(0);
            if(ui && m.Mapped(ui,0x170)){
                owner=m.Read(ui+0x16c).value_or(0);
                remembered=f.pausePage;
            }
        }
        return false;
    }
    // Accelerate only the outgoing gameplay HUD after native acceptance.
    // The incoming page still waits for a valid capture and opens at 1x.
    bool opening(const PlusMemory& m)const{
        return pending() && fromPlay && m.Read(context)==0x639ec4 &&
               m.Read(context+8)==source && m.Read(registry+4)==source &&
               m.Read(source)==0x639e64 && m.Read(context+12)==target;
    }
    // SELECT queues the book itself. Only fast-forward the outgoing
    // gameplay once the manager has accepted that exact transition.
    static bool enteringNotebook(const PlusMemory& m,U ctx){
        if(ctx!=context || m.Read(ctx)!=0x639ec4)return false;
        const U next=m.Read(ctx+12).value_or(0);
        if(!next || m.Read(next)!=0x63a3dc)return false;
        const U play=m.Read(ctx+8).value_or(0);
        return play && m.Read(registry+4)==play && m.Read(play)==0x639e64;
    }
    bool retiringHud(const PlusMemory& m,U lr)const{
        return (lr==0x59b578 || lr==0x59b584 || lr==0x59b590) &&
               (opening(m) || enteringNotebook(m,context));
    }
    U captureOwner(const PlusMemory& m,U ctx,U handoff=0)const{
        if(ctx!=context || (handoff ? m.Read(ctx+12)!=handoff : !opening(m)))return 0;
        U page=handoff?handoff:target;
        U ui=m.Read(ctx+4).value_or(0);
        U game=ui?m.Read(ui+0x16c).value_or(0):0;
        if(!game || !m.Mapped(game,0x11030) ||
           ((m.Read(game+0x13c).value_or(0)>>8)&255)!=4 ||
           (page!=m.Read(registry+16) && page!=m.Read(registry+24)))return 0;
        // The capture singleton is independent of game+0x100 (scene owner).
        // Only advance a new native request made by this PrepareOpen.
        U capture=m.Read(0x66889c).value_or(0);
        if(!capture || !m.Mapped(capture,0x188) || (m.Read(capture+0x184).value_or(0)>>16)!=1)return 0;
        return game;
    }
    // Only a normal inventory -> play handoff. Modal, Soaring, notebook,
    // and file screens keep their own completion rules.
    bool returning(const PlusMemory& m,U ctx)const{
        if(ctx!=context || !shown || m.Read(ctx)!=0x639ec4 || mapSpecial(m))return false;
        const U play=m.Read(registry+4).value_or(0);
        const U current=m.Read(ctx+8).value_or(0);
        return play && current && m.Read(play)==0x639e64 && m.Read(ctx+12)==play &&
               (current==m.Read(registry+12) || current==m.Read(registry+16) ||
                current==m.Read(registry+20) || current==m.Read(registry+24));
    }
    U point{},shortcut{},shortcutMask{};
    bool tatl{},instrument{},songs{},listBack{},rightInstrument{};
    // Project Restoration rst/input.cpp. Convert to native contact on
    // the same game poll as the pad, before Android has a chance to
    // coalesce an A/X/Y press or feed it to gameplay a second time.
    void restoration(std::array<U,4>& sample){
        const U held=sample[0],down=sample[1];
        shortcut=0;
        // Choose the owner on the press edge. Holding Right through the
        // end of a reminder must never turn the same press into a song.
        if(!(held&0x10) || !gameplay || pending() || (held&0x3008))rightInstrument=false;
        else if(down&0x10)rightInstrument=true;
        U mask=0;
        if(gameplay && !pending() && !(down&8)){
            if(held&0x1000)shortcut=touchSample(28,28,true); // ZL, pictograph
            else if(held&0x2000){
                // ZR + Right passes native Right through for Tatl reminders.
                if(tatl && (held&0x10))mask=0x2000;
                else if(held&1){mask=1;shortcut=touchSample(28,212,true);}
                else if(held&0x400){mask=0x400;shortcut=touchSample(292,28,true);}
                else if(held&0x800){mask=0x800;shortcut=touchSample(292,212,true);}
            }else if((held&0x10) && rightInstrument){
                mask=0x10;shortcut=touchSample(28,212,true);
            }
        }
        shortcutMask|=mask;
        for(int i=0;i<3;++i)sample[i]&=~shortcutMask;
        shortcutMask&=held;
    }
    void cancel(){dispatchStart=false;target=ready=point=0;touchTab=0;openingContact=false;}
    bool pending()const{return target!=0;}
    static bool idle(const PlusMemory& m){
        return m.Read(context+12)==0 && (m.Read(context+16).value_or(0)&0xffff)==0x101;
    }
    bool startMenu(const PlusMemory& m,U frame){
        if(m.Read(context)!=0x639ec4 || !idle(m) || mapSpecial(m))return false;
        source=m.Read(context+8).value_or(0);
        if(!source)return false;
        if(source!=m.Read(registry+4).value_or(0)){
            if(!shown)return false;
            closeRelease=true;
            return true;
        }
        const U ui=m.Read(context+4).value_or(0);
        const U game=ui?m.Read(ui+0x16c).value_or(0):0;
        if(!gameplay || !game || m.Read(source)!=0x639e64 ||
           ((m.Read(game+0x13c).value_or(0)>>8)&255)!=4)return false;
        if(game!=owner)remembered=Frame::Items;
        const U slot=remembered==Frame::Gear?12:remembered==Frame::Masks?24:
                     remembered==Frame::Map?20:16;
        target=m.Read(registry+slot).value_or(0);
        if(!target)return false;
        fromPlay=true;started=ready=frame;
        point=slot==12?touchSample(28,120,true):slot==24?touchSample(107,224,true):
              slot==16?touchSample(213,224,true):touchSample(160,220,true);
        return true;
    }
    static constexpr U inventoryMasks=0x7751d8+0x194;
    static U forms(const PlusMemory& m){
        const auto* slots=m.ram.at(inventoryMasks,24);
        U owned=0;
        if(slots)for(int i=0;i<24;++i)
            if(slots[i]>=0x32 && slots[i]<=0x34)owned|=1u<<(slots[i]-0x32);
        return owned;
    }
    void transform(PlusMemory m,std::array<U,4>& sample){
        const U down=sample[1]&0xe0;
        if(!down || (down&(down-1)) || !gameplay || pending() || (sample[0]&0x3f1f) || !idle(m))return;
        const U ui=m.Read(context+4).value_or(0);
        const U play=ui?m.Read(ui+0x16c).value_or(0):0;
        if(!play || m.Read(context+8)!=m.Read(registry+4) ||
           ((m.Read(play+0x13c).value_or(0)>>8)&255)!=4 || (m.Read(play+0xa78).value_or(~0u)>>16))return;
        const U actor=m.Read(play+0x20dc).value_or(0);
        if(actor<0x08000000 || actor>=0x40000000 || m.Read(play+0x4ac)!=actor ||
           (m.Read(actor).value_or(0)&0xffffff)!=0x020000 || !m.Mapped(actor,0x11df2))return;
        const U slot=down==0x80?0:down==0x40?1:2;
        auto* player=m.GetPointer(actor);
        if((m.Read(actor+0x11db4).value_or(0)&0x800000) || !(forms(m)&(1u<<slot)) || player[0x20b]==0x14 || player[0x11df1]==2 ||
           (slot!=2 && (m.Read(actor+0x11db4).value_or(0)&0x8000000)))return;
        // Project Restoration HandleFastTransform. Leave the player's equipped slots intact.
        constexpr unsigned char action[]={0x53,0x51,0x52};
        player[0x1fe]=player[0x200]=action[slot];
        player[0x11df1]=5;
        consumed|=down;
    }
    inline static std::atomic<bool> manualJump{false};
    U jumpActor{},jumpGame{},airActor{},airGame{};
    float momentum{};
    void launch(PlusMemory m,U actor,U game){
        airActor=actor;airGame=game;
        const float speed=std::bit_cast<float>(m.Read(actor+0x11e30).value_or(0));
        momentum=speed>0.f && speed<=12.f ? speed : 0.f;
    }
    void carry(PlusMemory m,U actor,U game){
        if(!momentum)return;
        if(!manualJump.load() || actor!=airActor || game!=airGame ||
           m.Read(game+0x20dc)!=actor || m.Read(actor+0xe14)!=0x1e1260 ||
           (m.Read(actor+0x94).value_or(~0u)&0xd) || m.Read(actor+0xdfc)!=0 ||
           (m.Read(actor+0x11db0).value_or(~0u)&0x38d01081) ||
           (m.Read(game+0xa78).value_or(~0u)>>16)){
            momentum=0;
            return;
        }
        // Only cancel the small passive decay of the native air action.
        // Keep the original heading, steering, braking and collision handling.
        const float speed=std::bit_cast<float>(m.Read(actor+0x11e30).value_or(0));
        const float drag=momentum-speed;
        if(!(speed>0.f && drag>=0.f && drag<=0.068f))momentum=0;
        else if(drag>0)m.Write(actor+0x11e30,std::bit_cast<U>(momentum));
    }
    // At -2/3 per update this reaches ~41.06 units over 11 updates.
    static constexpr float jumpSpeed=7.733f;
    void jump(PlusMemory m,std::array<U,4>& sample){
        constexpr U x=0x400;
        if(!manualJump.load() || !(sample[1]&x) || !gameplay || pending() ||
           (sample[0]&0x330e) || !idle(m) || m.Read(context)!=0x639ec4 ||
           m.Read(context+8)!=m.Read(registry+4))return;
        const U ui=m.Read(context+4).value_or(0);
        const U game=ui?m.Read(ui+0x16c).value_or(0):0;
        if(!game || ((m.Read(game+0x13c).value_or(0)>>8)&255)!=4 ||
           (m.Read(game+0xa78).value_or(~0u)>>16))return;
        const U p=m.Read(game+0x20dc).value_or(0);
        if(!p || m.Read(game+0x4ac)!=p || !m.Mapped(p,0x11e50) ||
           (m.Read(p).value_or(~0u)&0xffffff)!=0x020000 ||
           (m.Read(p+0x1fc).value_or(0)>>24)!=4 || m.Read(p+0xdfc)!=0 ||
           (m.Read(p+0x11db0).value_or(~0u)&0x38d01081))return;
        const U action=m.Read(p+0xe14).value_or(0);
        if(action!=0x1fc924 && action!=0x231e00 && action!=0x1e1260)return;
        consumed|=x;
        const U ground=m.Read(p+0x94).value_or(0);
        if(!(ground&1) || action==0x1e1260)return;
        jumpActor=p;jumpGame=game;
    }
    bool takeJump(const PlusMemory& m,U actor,U game){
        if(!jumpActor || actor!=jumpActor || game!=jumpGame)return false;
        jumpActor=jumpGame=0;
        const U action=m.Read(actor+0xe14).value_or(0);
        return manualJump.load() && gameplay && !pending() && idle(m) &&
            m.Read(game+0x20dc)==actor && (action==0x1fc924 || action==0x231e00) &&
            (m.Read(actor+0x94).value_or(0)&5)==1 &&
            !(m.Read(actor+0x11db0).value_or(~0u)&0x38d01081);
    }
    std::atomic<U> mapCommand{};
    U mapRelease{};
    void filter(const PlusMemory& m,std::array<U,4>& sample,U frame){
        jumpActor=jumpGame=0;
        if(mapRelease){
            sample[2]|=mapRelease;
            mapRelease=0;
        }
        U mapTab=0;
        if(U command=mapCommand.exchange(0)){
            // The atlas lives on a separate UI thread. Only accept its tab
            // request while the game still owns a normal, idle world map.
            if(command>=0x111 && command<=0x113){
                if(shown==Frame::Map && idle(m) &&
                   MmAtlas::mode(m,MmAtlas::owner(m))==MmAtlas::Browse)
                    mapTab=command-0x110;
            }else if(U key=MmAtlas::request(m,command)){
                sample={key,key,sample[2],0};
                mapRelease=key;
            }
        }
        // Restoration merges the two shoulder rows in instrument mode.
        // On retail the song list toggle is a contact on the music staff.
        if(instrument || listBack){
            rightInstrument=false;shortcutMask=0;shortcut=0;
            const bool heldB=sample[0]&2;
            if(songs && (sample[1]&2))listBack=true;
            if(instrument && ((sample[0]&8) || (listBack && songs && (sample[0]&2))))
                shortcut=touchSample(292,222,true);
            for(int i=0;i<3;++i){
                if(instrument){
                    if(sample[i]&0x1000)sample[i]|=0x200;
                    if(sample[i]&0x2000)sample[i]|=0x100;
                    sample[i]&=~0x3008u;
                }
                if(listBack)sample[i]&=~2u;
            }
            if(listBack && !heldB)listBack=false;
            return;
        }
        transform(m,sample);
        restoration(sample);
        jump(m,sample);
        const U held=sample[0];
        U requested=tab.exchange(0,std::memory_order_relaxed);
        if(mapTab)requested=mapTab;
        if(sample[1]&0xf0f)requested=0;
        // Between Items and Masks both touch and pad use native shoulders.
        if(!pending() && ((shown==Frame::Items && requested==Frame::Masks) ||
                          (shown==Frame::Masks && requested==Frame::Items))){
            const U direction=requested==Frame::Items?right:left;
            sample[0]|=direction;sample[1]|=direction;
        }else if(!pending() && requested && shown && requested!=shown && requested<=Frame::Map){
            touchTab=requested;
        }else if(!pending() && (sample[1]&0xf0f)==8 && startMenu(m,frame)){
            consumed|=8;
            dispatchStart=canDispatch(m);
            sample={};
            if(closeRelease && !dispatchStart)sample[0]=sample[1]=2;
        }else if(closeRelease){
            closeRelease=false;sample={0,0,2,0};
        }else if(!pending() && shown && (sample[1]&0xf0f)==2 && startMenu(m,frame)){
            // B is also used to back out of a selection. Only route it
            // directly when the active page is in its normal browse state.
            if(closeRelease && canDispatch(m)){
                dispatchStart=true;
                consumed|=2;
                sample={};
            }else closeRelease=false;
        }else if(pending()){
            const U current=m.Read(context+8).value_or(0);
            if(current!=source || (sample[1]&0xc0f) ||
               (frame-started>1 && idle(m)))cancel();
            else sample={};
        }
        for(int i=0;i<3;++i)sample[i]&=~consumed;
        consumed&=held;
    }
    U touch(const PlusMemory& m,U raw,U frame){
        if(dispatchStart)return 0;
        if(!pending())return raw?raw:shortcut;
        if(raw){cancel();return raw;}
        // One native contact followed by release. Never replay stale
        // START presses after a modal or cutscene becomes interactive.
        if(!fromPlay || frame!=ready || !idle(m))return 0;
        const auto play=m.Read(registry+4).value_or(0);
        if(!play || m.Read(context+8)!=play)return 0;
        openingContact=point!=0;
        return point;
    }
};
}
