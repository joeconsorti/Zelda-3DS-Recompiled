// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/plus_memory.hpp"
#include <array>

namespace saria::port {
// All title memory access stays on the game thread. Android gets a value
// snapshot, and can request a cursor operation only on the page it saw.
struct MmAtlas {
    static constexpr U save=0x7751d8, manager=0x72f5bc;
    enum Mode : U { Closed, Browse, Fly, Question };
    enum Field { Screen, Owls, Region, Maps, Cursor, Choice, Day, Minute, Hearts, Life,
                 MagicMax, Magic, Fairies, Hud, Scene, Slot, Restored, Count };
    using State=std::array<int,Count>;
    // Android owns the complete viewport on these screens. Never put a
    // retail map into the Vulkan queue, even before the next UI poll.
    static bool coversFrame(const State& state,bool ready){
        return ready && state[Screen]!=Closed;
    }
    static U owner(const PlusMemory& m){
        U p=m.Read(manager+8).value_or(0);
        return p && m.Read(0x656b14)==p && m.Read(p)==0x639e04 &&
            m.Mapped(p,0x794) ? p:0;
    }
    static Mode mode(const PlusMemory& m,U p){
        if(!p)return Closed;
        const U flags=m.Read(p+0x78c).value_or(~0u);
        // Update 599848 enters 595200 only for an owl selection. The
        // following byte is the native Yes/No substate.
        if((flags>>16)==1)return Fly;
        if((flags>>16)==0x101)return Question;
        if(!(flags>>16) && (flags>>8)==1 &&
           (m.Read(p+0x74c).value_or(~0u)&255)<6)return Browse;
        return Closed; // Includes dungeons and mapless rooms.
    }
    // Only the dungeon and mapless branches of MenuMapDungeon. Never claim
    // a warp, its confirmation or the optional unmodified world atlas.
    static bool localMap(const PlusMemory& m){
        U p=owner(m);
        if(!p)return false;
        U mode=m.Read(p+0x78c).value_or(~0u)>>8;
        return !mode || (mode==1 && (m.Read(p+0x74c).value_or(~0u)&255)==6);
    }
    static U enabled(const PlusMemory& m){return m.Read(save+0x14c).value_or(0)&1023;}
    static U gameContext(const PlusMemory& m){
        U ui=m.Read(manager+4).value_or(0);
        U game=ui?m.Read(ui+0x16c).value_or(0):0;
        return game && m.Mapped(game,0x86ac) &&
            ((m.Read(game+0x13c).value_or(0)>>8)&255)==4?game:0;
    }
    static int choice(const PlusMemory& m){
        U win=m.Read(0x6b372c).value_or(0);
        if(!win || !m.Mapped(win,0x434) || m.Read(win+0x3f4)!=0x1b93 ||
           m.Read(win+0x3dc)!=9)return -1;
        return int(m.Read(win+0x430).value_or(2)&3);
    }
    // Order is the save's collect register, not the order of the map regions.
    // The four boss exits (0x185d4c) and the scene entrance selector (0x12a878)
    // consult the current cycle. Gyorg and Twinmold share a word in that table.
    static U restored(const PlusMemory& m){
        const U remains=m.Read(save+0x1f8).value_or(0);
        if((remains&15u)==15u)return 15u;
        const U swamp=m.Read(save+0x1264).value_or(0);
        const U mountain=m.Read(save+0x1270).value_or(0);
        const U coastAndCanyon=m.Read(save+0x1284).value_or(0);
        return ((swamp&0x02) ? 1u : 0u) | ((mountain&0x8000) ? 2u : 0u) |
               ((coastAndCanyon&0x80000000u) ? 4u : 0u) | ((coastAndCanyon&0x20) ? 8u : 0u);
    }
    static State capture(const PlusMemory& m,bool worldPage,int hud){
        State s{};
        const U p=owner(m);
        Mode page=mode(m,p);
        if(page==Browse && !worldPage)page=Closed;
        if(page==Closed && !hud)return s;
        auto read=[&](U off){return m.Read(save+off).value_or(0);};
        s[Screen]=page;
        s[Hud]=page==Closed?hud:0;
        s[Day]=int(read(0x14));
        s[Minute]=int((read(0x20)&65535)*1440/65536);
        s[Hearts]=int(read(0x138)>>16);
        s[Life]=int(read(0x13c)&65535);
        s[Magic]=int(read(0x13c)>>24);
        s[MagicMax]=int(read(0x3688)>>16);
        if(page!=Closed){
            const U area=m.Read(p+0x74c).value_or(0);
            const U game=gameContext(m);
            s[Scene]=game?int(m.Read(game+0x148).value_or(~0u)&65535):-1;
            // Same current-file index as ClassicSaving. Pins live in Android
            // preferences, independent of the game save and the three-day cycle.
            s[Slot]=int(m.Read(0x7887f0).value_or(~0u)&65535);
            s[Restored]=int(restored(m));
            s[Region]=area&255;
            s[Cursor]=area>>24;
            s[Owls]=enabled(m);
            // 598b24 looks up region n as event byte 0x23, bit n.
            s[Maps]=(read(0x1270)>>24)&63;
            s[Fairies]=int(read(0x210));
            s[Choice]=page==Question?choice(m):-1;
        }
        return s;
    }
    // Request format: mode in the high byte, action in the low byte.
    // The only writable title fields are the two volatile cursor copies
    // used at 595670 and 595680. The game handles prompts and travel.
    static U request(PlusMemory m,U cmd){
        U p=owner(m),action=cmd&255;
        Mode page=mode(m,p);
        if(page==Closed || (cmd>>8)!=page || m.Read(manager+12)!=0)return 0;
        if(action==10)return 2; // B
        if(page==Browse)return action==11?0x200:action==12?0x100:0;
        if(page==Question){
            int selected=choice(m);
            if(selected<0 || selected>1)return 0;
            if(action==13)return selected?0x40:0x80;
            const U cursor=m.Read(p+0x74c).value_or(~0u)>>24;
            if(action==14 && cursor<10 && (enabled(m)&(1u<<cursor)))return selected?2:1;
            return 0;
        }
        if(action>=10 || !(enabled(m)&(1u<<action)))return 0;
        U game=gameContext(m);
        if(!game)return 0;
        m.Write8(p+0x74f,action);
        m.Write(game+0x86a8,action);
        return 1; // A opens the game's prompt, never directly warps.
    }
};
}
