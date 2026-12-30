// SPDX-License-Identifier: GPL-2.0-or-later
// Build this harness with the same ARM64 entry bridge as fresh.cpp.
#include "../phone/runner.hpp"
#include <array>
#include <cassert>
#include <algorithm>
using namespace saria;
using namespace saria::phone;

namespace {
constexpr U done=0xfffffff0;
constexpr U hole=0xffffffff, ret=0xe12fff1e;
using Program=std::array<U,5>;
Context setup(Program& ram){
    Context c{};
    c.ram=reinterpret_cast<unsigned char*>(ram.data());
    c.base=base;c.size=sizeof(ram);c.scheduled=true;
    c.r[14]=done;c.remaining=100;c.flags=0x60000000;
    return c;
}
Module build(const Program& p){
    GameOptions opts{};
    opts.flat_image=true;
    return compile_game(p,opts);
}
void compare(U opcode,U x,U y,U acc){
    // With a missing slot, the cold path must return to the real ADD and
    // BX LR. Use the same PC for both direct fallthrough and entry misses.
    const Program text={0xe320f000,opcode,0x02844001,ret,ret};
    auto altered=text;
    altered[1]=hole;
    auto full=build(text),partial=build(altered);
    assert(full.offsets[1]!=hole && partial.offsets[1]==hole);
    Executable aot(full.offsets,full.words),gap(partial.offsets,partial.words);
    port::Emergency rescue;
    gap.enableEmergency(rescue,text);
    auto ram=text;
    for(unsigned i=0;i<2;i++){
        auto a=setup(ram);
        a.r[4]=x;a.r[8]=y;a.r[6]=acc;
        auto b=a;
        const U entry=base+i*4;
        assert(aot.run(&a,entry)==bad_target && a.missing_target==done);
        assert(gap.run(&b,entry)==bad_target && b.missing_target==done);
        assert(a.fault_pc==b.fault_pc && a.remaining==b.remaining);
        assert(a.flags==b.flags && a.extra_flags==b.extra_flags);
        assert(std::equal(a.r,a.r+15,b.r));
        assert(rescue.slots==i+1 && rescue.recoveries==i+1);
    }
}
}
int main(){
    // SMUAD r4,r4,r8 at MM3D US 0x149dbc, plus exchange, subtraction
    // and accumulating variants, including both ways to set sticky Q.
    for(U mode:{0u,32u,64u,96u}){
        compare(0xe704f814|mode,0x80008000,0x80008000,0);
        compare(0xe7046814|mode,0x0001fffa,0xfffd0002,0x80000000);
        compare(0xe7046814|mode,0x80008000,0x80008000,0xffffffff);
    }
    Program text={0xe2844001,0xe2844001,ret,ret,ret};
    auto ram=text;
    auto module=build({hole,hole,ret,ret,ret});
    Executable exe(module.offsets,module.words);
    port::Emergency rescue;
    exe.enableEmergency(rescue,text);
    auto c=setup(ram);
    c.scheduled=false;
    assert(exe.run(&c,base)==bad_target && !rescue.slots);
    c=setup(ram);c.remaining=1;
    assert(exe.run(&c,base)==bad_target && !rescue.slots && c.r[4]==0);
    ram[1]^=1;
    c=setup(ram);
    assert(exe.run(&c,base)==bad_target && !rescue.slots && c.r[4]==0);
    ram=text;
    c=setup(ram);
    assert(exe.run(&c,base+1)==bad_target && !rescue.slots);
    // A gap must be safe in its entirety, even when the first instruction
    // alone could be handled. A store or branch must never run in a leaf.
    for(U unsafe:{0xe5801000u,ret}){
        ram[1]=text[1]=unsafe;
        c=setup(ram);
        assert(exe.run(&c,base)==bad_target && !rescue.slots && !c.r[4]);
    }
    ram[1]=text[1]=0xe2844001;
    for(Status reason:{host_failure,timeslice,kernel_call,bad_memory,limit}){
        c=setup(ram);c.fault_pc=base;
        assert(!port::recoverLeaf(rescue,c,reason,0,100,base,module.offsets,
            [&](U off,U& op){op=text[off/4];return true;},true));
        assert(!c.r[4] && !rescue.slots);
    }
    c=setup(ram);c.remaining=2;c.svc=42;
    assert(exe.run(&c,base)==timeslice && c.fault_pc==base+8 && c.r[4]==2 &&
           !c.remaining && !c.svc);
    c.remaining=2;
    assert(exe.run(&c,c.fault_pc)==bad_target && c.missing_target==done && c.r[4]==2);
    for(unsigned i=1;i<4;i++){
        c=setup(ram);
        assert(exe.run(&c,base)==bad_target && c.missing_target==done && c.r[4]==2);
    }
    c=setup(ram);
    assert(exe.run(&c,base)==bad_target && c.missing_target==base && !c.r[4]);
    assert(rescue.slots==8 && rescue.recoveries==4);
    puts("Emergency JIT: AOT parity, direct and indirect misses, predication, Q, budget, mutable RAM, Thumb and throttling passed");
}
