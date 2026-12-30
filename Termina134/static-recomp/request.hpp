// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/saves.hpp"
// MM has polymorphic requests rather than the fixed OOT asset record.
// Invoke the exact three operations of the worker (0x107cb4..0x107d44)
// synchronously. The request keeps ownership of its allocator and completion.
namespace saria {
struct AssetDispatch {
    const phone::Executable* executable{};
    U completed{},saveReads{};
    bool busy{};
    bool submit(Context& c,port::Memory& ram,const port::Saves& saves){
        const U object=c.r[1];
        if(!executable || busy || c.r[0]!=0x6f8188 || !ram.at(object,28) ||
           *ram.at(object+27,1)>1)return false;
        const U table=ram.get(object);
        if(!ram.at(table,32))return false;
        U result{};
        auto invoke=[&](U slot,U sdk=0){
            if(ram.get(object)!=table)return false;
            const U entry=sdk?sdk:ram.get(table+slot);
            if(entry<0x100000 || entry>=0x61cfb4 || entry%4)return false;
            constexpr U exit=0xfffffff0;
            auto child=c;
            child.r[0]=sdk?0x112d4c:object;child.r[14]=exit;
            busy=true;
            auto status=executable->run(&child,entry);
            busy=false;
            c.remaining=child.remaining;
            if(status!=bad_target || child.missing_target!=exit || child.r[13]!=c.r[13]){
                printf("asset callback %x[%x] entry=%x status=%u pc=%x svc=%x target=%x lr=%x r0=%x r1=%x\n",
                    table,slot,entry,status,child.fault_pc,child.svc,child.missing_target,child.r[14],child.r[0],child.r[1]);
                return false;
            }
            result=child.r[0];return true;
        };
        // 107bd8..107d44: the high byte selects a private save mount.
        // The first virtual method selects the read/write/delete handler.
        const bool save=*ram.at(object+27,1)==1;
        if(save && (!invoke(0,0x12d1f0) || result))return false;
        if(!invoke(8))return false;
        const U kind=result;
        if(save)printf("Save worker table=%x type=%u\n",table,kind);
        if(save && kind==2){
            // The delete worker (5a5188) uses the SDK archive object, which
            // the host-backed data: mount does not create. Use the same slot
            // store as stream I/O, preserving the worker's result at +8 and
            // its normal unmount and completion callbacks below.
            using port::Saves;
            const auto* name=ram.terminated(object+28,sizeof("data:/save0.bin"));
            const auto rc=table==0x63a268 && ram.get(table+28)==0x5a5188 && name
                ? saves.erase(reinterpret_cast<const char*>(name)) : Saves::error;
            U code=rc==Saves::missing?0xc8804478u:0xd9004586u;
            if(rc==Saves::success){
                if(!invoke(0,0x13c120))return false;
                code=result;
            }
            if(!ram.put(object+8,code))return false;
        }else if(kind>2 || !invoke(20+4*kind))return false;
        if(save && (!invoke(0,0x13c20c) || result))return false;
        if(!invoke(16))return false;
        if(save && !kind)++saveReads;
        ++completed;
        c.r[0]=1;
        return true;
    }
};
}
