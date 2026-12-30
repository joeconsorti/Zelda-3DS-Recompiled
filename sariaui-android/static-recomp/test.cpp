// SPDX-License-Identifier: GPL-2.0-or-later
#include "runtime.hpp"
#include <cassert>
#include <cstdio>
using namespace saria;
extern "C" Status test_flags(Context*);
int main() {
    unsigned char mem[128]{};
    Context c{};
    c.base=0x2000;
    c.size=sizeof(mem);
    c.ram=mem;
    c.r[13]=0x2080;
    c.r[14]=0xfffffff0;
    c.r[1]=0x2001;
    c.service=[](void*, U id, U* r) { r[0]=r[2]+1; return id==7; };
    c.remaining=100000;
    for (U i=1;i<=999;++i) {
        auto sample=c;
        sample.r[0]=i;
        assert(saria_run(&sample)==ok);
        const auto sum=i*(i+1)/2;
        assert(sample.r[0]==sum+1 && sample.r[2]==sum && sample.r[13]==0x2080);
        U stored{};
        std::memcpy(&stored,mem+1,4);
        assert(stored==sum && sample.remaining==100000-(7+3*i));
    }
    c.r[0]=3;
    auto small=c;
    small.remaining=2;
    assert(saria_run(&small)==limit && small.fault_pc==0x1014);
    auto bad=c;
    bad.r[1]=0x207e;
    assert(saria_run(&bad)==bad_memory && bad.fault_pc==0x1008);
    bad=c;
    bad.r[1]=0x207c;
    assert(saria_run(&bad)==bad_return && bad.fault_pc==0x1010);
    bad=c;
    bad.service=nullptr;
    assert(saria_run(&bad)==host_failure && bad.fault_pc==0x100c);
    assert(saria_run(nullptr)==invalid_input);
    c.r[0]=0x7fffffff;
    c.r[1]=1;
    assert(test_flags(&c)==ok && c.r[3]==5 && c.flags==0x90000000);
    c.r[0]=0xffffffff;
    c.r[3]=0;
    assert(test_flags(&c)==ok && c.r[3]==0 && c.r[4]==6 && c.flags==0x60000000);
    std::puts("999 native loop/call/memory cases, traps, host bridge and flags passed");
}
