// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm_owl_text.hpp"
#include "mm3d/classic_owl_return.h"
#include <array>
#include <algorithm>

namespace saria::port {
// Keep the save prompt and the two-page arrival notice mutually exclusive.
// US 1.1 uses the same message IDs, with a shorter retail archive entry.
struct ReturnMemory:PlusMemory {
    U player;
    std::optional<U> Read(U at)const{
        if(at==0x6b3724)return PlusMemory::Read(0x6b372c);
        // OwlReturn's preflight reads the isolated one-entry archive.
        if(at>=0x6b373c && at<=0x6b3748)return PlusMemory::Read(Memory::messageBase+at-0x6b3738);
        auto word=PlusMemory::Read(at);
        if(at==player+0xe14){
            if(word==0x1fc924)return 0x1fcb34;
            if(word==0x22ce78)return 0x22d06c;
        }
        if(word==0x58da44 && at>0x268 && (PlusMemory::Read(at-0x268).value_or(0)&65535)==0x1b2)
            return 0x58d8d4;
        return word;
    }
};

struct OwlArrival {
    MM3D::ClassicSaving::OwlReturn notice{};
    U owner{},remaining{};
    void reset(){
        owner=remaining=0;notice={};
        MM3D::ClassicSaving::resume_notice=false;
        MM3D::ClassicSaving::resume_text_active=false;
    }
    void arm(PlusMemory& m){
        reset();
        const auto controller=m.Read(0x72f5c0).value_or(0);
        if(!controller || !MM3D::ClassicSaving::enabled)return;
        owner=m.Read(controller+0x16c).value_or(0);
        if(!owner || m.Read(0x1fc924)!=0xe92d4ff0 || m.Read(0x224d04)!=0xe92d41f0 ||
           m.Read(0x22ce78)!=0xe92d43f0 || m.Read(0x58da44)!=0xe1d021fc ||
           m.Read(0x2004d4)!=0xe92d4010)return;
        // Prove the current language's actual return script can be installed
        // before holding input or attempting a native conversation.
        MM3D::ClassicSaving::resume_text_active=true;
        const bool ready=owlMessage(m,0x6b3740)==Memory::messageBase;
        MM3D::ClassicSaving::resume_text_active=false;
#ifndef __ANDROID__
        if(getenv("MM_RESUME_TEST"))printf("Owl return preflight=%u owner=%x window=%x archive=%x\n",ready,owner,
            m.Read(0x6b372c).value_or(0),m.Read(0x6b3744).value_or(0));
#endif
        if(!ready){owner=0;return;}
        MM3D::ClassicSaving::resume_notice=true;
        remaining=180;
    }
    void observe(PlusMemory& m){
        if(!owner)return;
        const auto ctrl=m.Read(0x72f5c0).value_or(0);
        if(!ctrl || m.Read(ctrl+0x16c)!=owner || !MM3D::ClassicSaving::enabled ||
           (!notice.player && (!remaining || !MM3D::ClassicSaving::resume_notice))){
            reset();return;
        }
        if(remaining)--remaining;
    }
    void idle(Memory& ram,Context& c,U pc){
        auto& r=c.r;r[4]=r[0];c.continuation=pc+4;
        if(!remaining || r[1]!=owner || !MM3D::ClassicSaving::ResumeNoticeArmed())return;
        ReturnMemory m{{ram},r[0]};
        std::array<U,16> regs{};
        std::copy_n(r,15,regs.begin());
        if(notice.Enter(m,regs)){
            std::copy_n(regs.begin(),15,r);
            c.continuation=0x224d04;
#ifndef __ANDROID__
            if(getenv("MM_RESUME_TEST"))puts("Owl return entered on idle");
#endif
        }
    }
    void finish(PlusMemory& m,Context& c){
        // US 1.1 reads [player+0x11dd0]->flags at 0x22cf0c even when
        // the focus pass has already released the injected conversation.
        // Revalidate against the live item list, never revive a stale actor.
        const U player=notice.player,owl=notice.target,play=notice.play;
        if(notice.Finish(m,c.r)){
            const U focus=m.Read(player+0x11dd0).value_or(0);
            ReturnMemory current{m,player};
            if(!focus && owl && m.Read(play+0x20dc)==player &&
               MM3D::ClassicSaving::OwlReturn::FindOwl(current,play,player)==owl)
                m.Write(player+0x11dd0,owl);
#ifndef __ANDROID__
            if(getenv("MM_RESUME_TEST"))printf("Owl focus before=%x after=%x expected=%x base=%x player=%x\n",
                focus,m.Read(player+0x11dd0).value_or(0),owl,c.r[5],player);
#endif
#ifndef __ANDROID__
            if(getenv("MM_RESUME_TEST"))puts("Owl return dismissed");
#endif
            reset();
        }
        c.r[7]=c.r[4]+0x10000;
    }
};
}
