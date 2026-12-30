// SPDX-License-Identifier: GPL-2.0-or-later
#include "api.hpp"
#include <initializer_list>
#include <cassert>
#include <cstdio>
using namespace saria;
int main() {
    constexpr U base=0x100000;
    alignas(16) unsigned char data[8192]{};
    Context c{};
    c.base=base;
    c.ram=data;
    c.size=sizeof(data);
    assert(saria_initial_size()==52);
    assert(!saria_initialize(data,35) && !saria_initialize(nullptr,8192));
    assert(saria_initialize(data,c.size) && data[0]==42);
    assert(saria_run(&c)==invalid_input);
    for (U offset:{100u,101u,4094u,4096u,8188u}) {
        c.r[0]=base+offset;
        c.remaining=100;
        c.flags=0x90000000;
        c.exclusive_addr=c.r[0];
        c.exclusive_width=offset==100?4:0;
        assert(saria_run(&c)==kernel_call && c.svc==9);
        assert(c.r[2]==42 && data[offset]==42 && !c.exclusive_width);
        assert(c.flags==0x90000000 && c.fault_pc==base+12 && c.dispatched==4);
        assert(c.remaining==96);
        assert(saria_start(&c,c.fault_pc+4)==kernel_call && c.svc==10 && c.r[3]==43);
        assert(c.dispatched==2 && c.remaining==94);
    }
    for (U addr:{0u,base-4,base-1,base+8189,base+8192,0xfffffffcu,0xffffffffu}) {
        c.r[0]=addr;
        c.remaining=100;
        assert(saria_run(&c)==bad_memory && c.fault_pc==base+4);
        assert(saria_start(&c,base+8)==bad_memory && c.fault_pc==base+8);
    }
    c.remaining=100;
    assert(saria_start(&c,base+3)==bad_target && !c.dispatched && c.remaining==100);
    assert(saria_start(&c,base+52)==bad_target);
    assert(saria_start(&c,base+24)==timeslice && c.fault_pc==base+24);
    assert(c.dispatched==100 && !c.remaining);
    c.remaining=100;
    assert(saria_start(&c,base+28)==bad_target);
    c.r[0]=base+80;
    assert(saria_start(&c,base+48)==unsupported);
    c.remaining=100;
    data[1]=0x7e;
    assert(saria_start(&c,base+36)==kernel_call && c.svc==11);
    assert(c.r[4]==0xe3a07e2a && c.r[5]==0x7e);
    assert(saria_shader_count()>=34);
    for(U i=0;i<saria_shader_count();++i) {
        U bytes{};
        auto words=saria_shader(saria_shader_name(i),&bytes);
        assert(words && *words==0x07230203 && bytes>=20 && bytes%4==0);
    }
    U bytes=1;
    assert(!saria_shader_name(saria_shader_count()));
    assert(!saria_shader("missing",&bytes) && bytes==0);
    std::puts("Static image, RAM bounds, flags, reservations, service exits, resume, loop limit and shaders passed");
}
