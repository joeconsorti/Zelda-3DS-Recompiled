// SPDX-License-Identifier: GPL-2.0-or-later
#include "../emergency.hpp"
#include "../../offline/api.hpp"
#include "../../phone/native.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace saria;
using namespace saria::port;
constexpr U base=phone::base;
int main(){
    alignas(16) unsigned char ram[SARIA_INITIAL_BYTES];
    assert(saria_initialize(ram,sizeof ram));
    Context c{};
    c.base=base;c.ram=ram;c.size=sizeof ram;c.remaining=100;
    c.r[0]=0x80000001;c.r[1]=0x41000001;c.r[14]=0xfffffff0;
    Emergency jit;
    auto rc=saria_start(&c,base);
    assert(rc==unsupported && c.fault_pc==base+4 && c.dispatched==1 && c.r[7]==12);
    assert(!jit.resume(c,rc,1,1)); // insufficient budget for the pair
    assert(!jit.slots && !c.r[4] && !c.r[5]);
    assert(jit.resume(c,rc,1,2)==2 && c.fault_pc==base+12);
    const Wide product=Wide(int64_t(int32_t(c.r[0]))*int32_t(c.r[1]));
    assert(c.r[4]==product>>32 && c.r[5]==(product+0x80000000)>>32);
    assert(c.r[7]==12);
    rc=saria_start(&c,c.fault_pc);
    assert(rc==bad_target && c.missing_target==0xfffffff0 && c.dispatched==2 && c.r[7]==13);
    assert(!jit.resume(c,rc,5,100));
    auto enter=[&](U index){
        c.remaining=100;
        assert(saria_start(&c,base+4*index)==bad_target && c.dispatched==0);
        return jit.resume(c,bad_target,10,100);
    };
    // Explicitly omitted entries exercise predication, flag propagation
    // and both halfword directions, independently of offline coverage.
    c.r[0]=~0u;c.r[1]=0x87654321;c.r[6]=19;c.flags=0;
    assert(enter(5)==4 && c.fault_pc==base+36);
    assert(c.r[2]==0x6543ffff && c.r[3]==0xffff6543 && c.r[0]==0 && c.r[6]==19);
    assert(c.flags==0x60000000 && c.r[14]==0xfffffff0);
    assert(enter(10)==1 && c.r[8]==65535);
    assert(!enter(12) && !enter(15)); // partial unsupported and oversized gaps
    assert(!enter(27)); // no AOT continuation
    c.missing_target=base;
    assert(!jit.resume(c,bad_target,12,100)); // existing AOT always wins
    c.missing_target=base+1;
    assert(!jit.resume(c,bad_target,12,100));
    c.missing_target=base+4;
    for(Status reason:{bad_memory,invalid_input,host_failure,limit,timeslice,kernel_call})
        assert(!jit.resume(c,reason,12,100));
    ram[4]^=1;
    assert(!jit.resume(c,bad_target,12,100));
    ram[4]^=1;
    assert(enter(1)==2);
    assert(!enter(1) && jit.recoveries==4 && jit.slots==9);
    assert(jit.resume(c,bad_target,Emergency::window+1,100)==2);
    // A missing read-only BLX callee runs only after a real dispatch miss.
    // It must return to the caller with registers intact on rejection.
    Emergency calls;
    Context reader{};
    reader.base=base;reader.ram=ram;reader.size=sizeof ram;reader.remaining=30;
    reader.r[3]=base+24*4;reader.r[4]=0xfffffff0;
    rc=saria_start(&reader,base+21*4);
    assert(rc==bad_target && reader.missing_target==base+24*4);
    auto initial=reader;
    for(U i:{21,25,26}){
        ram[i*4]^=1;
        assert(!calls.resume(reader,rc,2,10) && !reader.r[0] && !calls.slots);
        ram[i*4]^=1;
    }
    assert(!calls.resume(reader,rc,2,2));
    assert(calls.resume(reader,rc,2,3)==3 && reader.r[0]==11 && reader.fault_pc==base+22*4);
    assert(saria_start(&reader,reader.fault_pc)==bad_target && reader.missing_target==0xfffffff0);
    assert(reader.r[0]==12 && !calls.resume(reader,bad_target,4,10));
    for(U i=1;i<Emergency::maxCalls;++i){
        reader=initial;
        assert(calls.resume(reader,rc,10+i,3)==3);
    }
    reader=initial;
    assert(!calls.resume(reader,rc,500,3) && !reader.r[0]);
    assert(calls.resume(reader,rc,Emergency::window+2,3)==3);
    std::puts("ARM64 indirect call, caller and return checks, rollback and throttle passed");
    std::puts("AOT -> ARM64 JIT -> AOT, flags, fallback bounds and rejection tests passed");
}
