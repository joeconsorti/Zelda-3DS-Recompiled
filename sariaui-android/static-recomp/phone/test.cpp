// SPDX-License-Identifier: GPL-2.0-or-later
#include "runner.hpp"
#include "../pica_setup.hpp"
#include <cassert>
#include <cstdio>
using namespace saria;
using namespace saria::phone;
int main(){
    U roots[]={base,base+32,base+44,base+52,base+60,base+68,base+76};
    U words[]={
        0xe92d4010,0xe3a00000,0xe0800001,0xe2511001,0x1afffffc,0xeb000001,0xef000009,0xe8bd8010,
        0xe2800007,0xe12fff1e,0,
        0xe5910000,0xe12fff1e,
        0xe12fff12,0xe12fff1e,
        0xeafffffe,0xe12fff1e,
        0xe1a00101,0xe12fff1e,
        0xee300a20,0xe12fff1e
    };
    auto m=compile(words,roots);
    Executable exe(m.offsets,m.words);
    unsigned char ram[512]{};
    Context c{};
    c.ram=ram;c.size=512;c.base=base;c.r[13]=base+512;
    c.service=[](void*,U id,U* r){r[0]+=3;return id==9;};
    for(U i=1;i<=500;++i){
        c.r[1]=i;c.r[14]=0;c.remaining=5000;
        assert(exe.run(&c,base)==ok&&c.r[0]==i*(i+1)/2+10&&c.r[13]==base+512);
    }
    c.r[1]=base+509;c.r[14]=0;
    assert(exe.run(&c,base+44)==bad_memory&&c.fault_pc==base+44);
    c.r[2]=base+40;
    assert(exe.run(&c,base+52)==bad_target&&c.missing_target==base+40);
    c.r[2]=base+68;c.r[1]=11;
    assert(exe.run(&c,base+52)==ok&&c.r[0]==44);
    c.remaining=12;
    assert(exe.run(&c,base+60)==limit&&c.remaining==0&&c.fault_pc==base+60);
    c.remaining=2;fp_write<float>(c,0,2);fp_write<float>(c,1,3);
    assert(exe.run(&c,base+76)==ok&&fp_read<float>(c,0)==5);
    PicaSetup gpu;
    U list[]={42,0xf0012,0x12345678,0xf0010};
    assert(gpu.submit(reinterpret_cast<unsigned char*>(list),16)&&gpu.regs[18]==42);
    list[1]=0xf022e;
    assert(!gpu.submit(reinterpret_cast<unsigned char*>(list),16)&&gpu.writes.size()==2);
    std::puts("A32 to ARM64 native execution, branch linking, traps and GPU setup passed");
}
