// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic offline image. Exercise the compiled single-precision operations
// against the scalar reference rules, including saved NZCV and bad alignment.
#include "api.hpp"
#include <array>
#include <cassert>
#include <cstdio>
using namespace saria;
int main(){
    constexpr U base=0x100000;
    std::array<unsigned char,8192> memory{};
    assert(saria_initialize(memory.data(),memory.size()));
    Context c{};
    c.base=base;c.ram=memory.data();c.size=memory.size();
    auto enter=[&](U offset){
        c.remaining=100;
        return saria_start(&c,base+offset);
    };
    constexpr U samples[]={0,0x80000000,1,0x807fffff,0x3f800000,0xc0100000,0x4f000000,
                           0x4f800000,0x7f800000,0xff800000,0x7fc01000,0xffffffff};
    for(U mode:{0u,0x03000000u})for(U x:samples)for(U y:samples){
        c.fp_mode=mode;
        c.fp[0]=x;c.fp[1]=y;c.fp[9]=x;
        const float a=fp_read<float>(c,0),b=fp_read<float>(c,1);
        auto compare=[](float x,float y){
            return x<y?0x80000000u:x==y?0x60000000u:x>y?0x20000000u:0x30000000u;
        };
        c.flags=0x90000000;
        assert(enter(0)==kernel_call && c.svc==1 && c.flags==0x90000000);
        assert(c.fp_flags==compare(a,b));
        assert(enter(8)==kernel_call && c.svc==2);
        assert(c.flags==compare(a,b) && c.fp_flags==compare(a,0.f));
        assert(c.fp[2]==std::bit_cast<U>(float(int32_t(x))));
        assert(c.fp[3]==std::bit_cast<U>(float(y)));
        assert(c.fp[4]==fp_truncate<true>(a) && c.fp[5]==fp_truncate<false>(b));
    }
    c.r[0]=base+512;c.r[1]=base+1024;
    memory[512]=17;
    assert(enter(36)==kernel_call && memory[1024]==17 && c.fp[7]==0xef000003);
    c.r[0]++;
    assert(enter(40)==bad_memory && c.fault_pc==base+40);
    c.r[1]++;
    assert(enter(44)==bad_memory && c.fault_pc==base+44);
    std::puts("Flat image single-precision comparisons, conversions, literals and alignment passed");
}
