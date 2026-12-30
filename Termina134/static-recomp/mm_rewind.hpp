// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm_classic.hpp"
#include "port/plus_memory.hpp"

namespace saria::port {
// Restoration's StateSotSave sits between Play and DayTelop. Retail
// has no such state. Latch GoingBackInTime during Play and use the
// native ending snapshot builder once at entry to DayTelop.
struct Rewind {
    U remaining{},slot=3,stack{},dayState{},lr{};
    void confirm(PlusMemory& m,U play,U event){
        if(stack || event!=0x16 || !MM3D::ClassicSaving::enabled)return;
        const U root=m.Read(0x72f5c0).value_or(0);
        if(!root || m.Read(root+0x16c)!=play ||
           (m.Read(play+0x13c).value_or(0)&65535)!=0x402)return;
        remaining=1800;slot=ClassicSession::current(m);
#ifndef __ANDROID__
        if(getenv("MM_TIME_TEST"))printf("Rewind confirmed slot=%u\n",slot);
#endif
    }
    void observe(PlusMemory& m){
        if(stack || slot>=3)return;
        // Play is torn down twice during the rewind. Do not infer a
        // cancellation from a freed state or a transient scene owner.
        // Expire on file select, timeout, or disabling classic saving.
        const auto root=m.Read(0x72f5c0).value_or(0);
        const auto play=root?m.Read(root+0x16c).value_or(0):0;
        if(!MM3D::ClassicSaving::enabled || !remaining ||
           (play && (m.Read(play+0x13c).value_or(0)&65535)==0x602)){
            *this={};return;
        }
        --remaining;
    }
    bool enter(PlusMemory& m,Saves& fs,Context& c,U pc){
        auto& r=c.r;
        c.continuation=pc+4;
        if(stack){
            if(r[13]!=stack || slot>=3 || ClassicSession::current(m)!=slot)return false;
            const auto* data=m.GetPointer(stack+24);
            const bool saved=ClassicStore{slot,fs}.permanent({data,ClassicStore::size});
#ifndef __ANDROID__
            if(getenv("MM_TIME_TEST"))printf("Rewind permanent slot=%u saved=%d day=%u time=%04x owl=%u\n",
                slot,saved,m.Read(stack+24+20).value_or(~0u),m.Read(stack+24+32).value_or(0)&65535,data[ClassicStore::owl]);
#endif
            r[13]+=space;r[14]=lr;r[0]=dayState;r[4]=r[0];
            *this={};
            return saved;
        }
        r[4]=r[0]; // displaced MOV in DayTelop constructor
#ifndef __ANDROID__
        if(getenv("MM_TIME_TEST"))printf("Rewind entry slot=%u current=%u day=%u time=%04x sp=%x\n",slot,ClassicSession::current(m),
            m.Read(0x7751ec).value_or(~0u),m.Read(0x7751f8).value_or(0)&65535,r[13]);
#endif
        if(!MM3D::ClassicSaving::enabled || slot>=3 || ClassicSession::current(m)!=slot ||
           m.Read(0x7751ec)!=0 || (m.Read(0x7751f8).value_or(0)&65535)!=0x4000){
            *this={};return true;
        }
        // A stack-local SaveFile and its owned data, alive until the
        // snapshot routine returns through this same compiled entry.
        if(r[13]<0xe000000+space+0x4000 || r[13]>Memory::stackTop ||
           !m.Mapped(r[13]-space,space))return false;
        stack=r[13]-space;dayState=r[0];lr=r[14];
        std::memset(m.GetPointer(stack),0,space);
        m.Write(stack+8,stack+24);
        r[0]=0;r[1]=r[13]=stack;r[14]=pc;c.continuation=0x188114;
        return true;
    }
    static constexpr U space=24+ClassicStore::size;
};
}
