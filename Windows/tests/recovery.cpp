// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the actual Win64 dispatcher, using only synthetic guest inputs.
#include "backend.hpp"
#include "recovery.hpp"
#include <cassert>
#include <cstdio>
using namespace saria;
using namespace saria::phone;
using namespace saria::win64;
constexpr U hole=~0u,nop=0xe320f000,ret=0xe12fff1e,endPC=0xfffffff0;

struct Test {
    std::vector<U> code,ram;
    Module mod;
    Test(std::initializer_list<U> text,std::initializer_list<U> missing):code(text),ram(code){
        mod.offsets.resize(code.size());
        plan.clear();for(U op:code)plan.push_back({op});
        for(U i:missing)mod.offsets.at(i)=hole;
    }
    Context start(Wide budget=50){
        Context c{};
        c.base=base;c.ram=reinterpret_cast<unsigned char*>(ram.data());c.size=ram.size()*4;
        c.r[14]=endPC;c.scheduled=true;c.remaining=budget;
        return c;
    }
};

int main(){
    assert(recoveryTest());
    { // Exact-budget fallthrough, two entry points and session throttling.
        Test t({nop,0xe2844001,0xe2844001,ret},{1,2});
        Program exe(t.code,t.mod,{});
        auto c=t.start(3);
        exe.enableRecovery=false;
        assert(exe.run(c,base)==unsupported && c.fault_pc==base+4 && !c.r[4]);
        exe.enableRecovery=true;
        c=t.start(2);
        assert(exe.run(c,base)==unsupported && !c.r[4] && !exe.recoveredSlots());
        t.ram[2]^=1;c=t.start();
        assert(exe.run(c,base+4)==bad_target && !c.r[4] && !exe.recoveredSlots());
        t.ram=t.code;
        for(U i=0;i<4;++i){
            bool skip=i&1;c=t.start(skip?2:3);
            assert(exe.run(c,base+4*skip)==timeslice && c.r[4]==2 && c.fault_pc==base+12);
            assert(c.dispatched==(skip?2:3) && !c.missing_target && !c.remaining);
        }
        c=t.start();
        assert(exe.run(c,base+4)==bad_target && !c.r[4] && exe.recoveredSlots()==8);
        c=t.start();
        assert(exe.run(c,base+12)==bad_target && c.missing_target==endPC && exe.recoveredSlots()==8);
    }
    for(U op:{0xeb000000u,0xe12fff33u}){
        // A direct or indirect branch must retain both the target and LR.
        Test t({op,nop,0xe2855001,ret},{2});
        Program exe(t.code,t.mod,{});
        auto c=t.start();c.r[3]=base+8;
        assert(exe.run(c,base,base+4)==ok && c.r[5]==1 && c.r[14]==base+4);
        assert(exe.recoveredSlots()==1 && c.dispatched==3);
    }
    for(U illegal:{0xe5801000u,ret,0xef000000u,0xe28ff004u,0xffffffffu}){
        Test t({0xe2844001,illegal,ret},{0,1});
        Program exe(t.code,t.mod,{});
        auto c=t.start();
        assert(exe.run(c,base)==bad_target && !c.r[4] && !exe.recoveredSlots() && t.ram==t.code);
    }
    {
        Test t({nop,nop,nop,nop,nop,ret,nop},{0,1,2,3,4,6});
        Program exe(t.code,t.mod,{});
        auto c=t.start();
        assert(exe.run(c,base)==bad_target && exe.run(c,base+24)==bad_target);
        c.scheduled=false;assert(exe.run(c,base+16)==bad_target && !exe.recoveredSlots());
    }
    { // Android ARM64 reference vectors, including predicated register writes.
        Test t({0xe6802411,0xe6803451,0xe2900001,0x13a06001,ret},{0,1,2,3});
        Program exe(t.code,t.mod,{});
        auto c=t.start(4);c.r[0]=~0u;c.r[1]=0x87654321;c.r[6]=19;
        assert(exe.run(c,base)==timeslice && c.flags==0x60000000 && c.r[6]==19);
        assert(!c.r[0] && c.r[2]==0x6543ffff && c.r[3]==0xffff6543);
    }
    {
        Test t({0xe754f110,0xe755f130,0xe704f814,ret},{0,1,2});
        Program exe(t.code,t.mod,{});
        auto c=t.start(3);c.r[0]=0x80000001;c.r[1]=0x41000001;c.r[8]=0x80008000;
        Wide product=Wide(int64_t(int32_t(c.r[0]))*int32_t(c.r[1]));
        assert(exe.run(c,base)==timeslice && c.r[5]==(product+0x80000000ull)>>32);
        c=t.start(1);c.r[4]=c.r[8]=0x80008000;
        assert(exe.run(c,base+8)==timeslice && c.r[4]==0x80000000 && c.extra_flags==(1u<<27));
    }
#ifdef TERMINA_BOOT
    Test t({0xe12fff33,nop,0x47702007,ret},{2});
#else
    Test t({0xeb000000,nop,0xe3a00007,ret},{2,3});
#endif
    Program exe(t.code,t.mod,{});
    auto c=t.start();
    for(unsigned i=0;i<=port::RecoveryLimits::maxCalls;i++){
        c=t.start(3);c.r[3]=base+9;
        if(i<port::RecoveryLimits::maxCalls)
            assert(exe.run(c,base)==timeslice && c.r[0]==7 && c.fault_pc==base+4 && !c.missing_target);
        else assert(exe.run(c,base)==bad_target && !c.r[0]);
    }
    assert(exe.recoveredSlots()==2*port::RecoveryLimits::maxCalls);
    puts("Win64 recovery passed: AOT boundaries, calls, budgets, flags, rollback and limits.");
}
