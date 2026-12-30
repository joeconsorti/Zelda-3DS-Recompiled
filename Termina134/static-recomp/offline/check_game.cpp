// SPDX-License-Identifier: GPL-2.0-or-later
#include "api.hpp"
#include "checks.hpp"
#include <cstdio>
#include <vector>
using namespace saria;
void saria::check_game(Results& report) {
    Context c{};
    c.base=0x100000;
    c.size=0x700000;
    std::vector<unsigned char> ram(c.size);
    c.ram=ram.data();
    CHECK_TEST(saria_initial_size()==4567040 && saria_initialize(c.ram,c.size));
    c.r[13]=0x800000;
    c.r[14]=0xabcdef00; // return to a deliberately unmapped test address
    c.remaining=1000000;
    U calls{};
    c.opaque=&calls;
    c.service=[](void* arg,U svc,U* regs) {
        if (svc!=0x27 || regs[1]!=0xffff8000u || ++*static_cast<U*>(arg)!=1) return false;
        regs[0]=0;
        regs[1]=0x8001;
        return true;
    };
    auto result=saria_start(&c,0x4c9778);
    std::printf("Initializer stop %u at %08x, destination %08x, SP %08x, %llu slots, %u services\n",
                result,c.fault_pc,c.missing_target,c.r[13],(unsigned long long)c.dispatched,calls);
    std::fflush(stdout);
    CHECK_TEST(result==bad_target && c.missing_target==0xabcdef00 && c.r[13]==0x800000);
    CHECK_TEST(c.dispatched==35616 && calls==1);
    report.dispatched=c.dispatched;
}
#ifndef __ANDROID__
int main() {
    Results result;
    check_game(result);
}
#endif
