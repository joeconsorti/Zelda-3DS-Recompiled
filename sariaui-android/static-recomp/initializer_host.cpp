// SPDX-License-Identifier: GPL-2.0-or-later
// Isolated, single-threaded constructor check. No IPC, renderer or file access.
#include "runtime.hpp"
#include <cstdio>
#include <vector>
using namespace saria;
int main() {
    constexpr U stack=0x800000, size=4567040;
    Context c{};
    c.base=0x100000;
    c.size=stack-c.base;
    std::vector<unsigned char> memory(c.size);
    if (std::fread(memory.data(),1,size,stdin)!=size || std::fgetc(stdin)!=EOF) return 2;
    c.ram=memory.data();
    c.r[13]=stack;
    c.r[14]=0xabcdef00;
    c.remaining=1000000;
    U duplicates=0;
    c.opaque=&duplicates;
    c.service=[](void* instance,U service,U* regs) {
        auto& count=*static_cast<U*>(instance);
        if (service!=0x27 || regs[1]!=0xffff8000u || count!=0) return false;
        ++count;
        regs[0]=0;
        regs[1]=0x8001; // test-only duplicate of the current thread handle
        return true;
    };
    const Status status=saria_run(&c);
    std::printf("Initializer status %u, fault %08x, steps %llu, test duplicates %u\n",
                U(status),c.fault_pc,static_cast<unsigned long long>(1000000-c.remaining),duplicates);
    return status==ok && c.r[13]==stack && duplicates==1 && c.remaining==1000000-35616 ? 0 : 1;
}
