// SPDX-License-Identifier: GPL-2.0-or-later
// Compare output lines for identical seeds on the ARM64 and Win64 paths.
// No ROM is needed. Each test starts with a new session.
#include "port/recovery_limits.hpp"
#include "port/emergency_leaf.hpp"
#include <cassert>
#include <cstdio>
#include <random>
using namespace saria;
int main(){
    std::mt19937 rng(113);
    constexpr U special[]={0,1,0xffffffff,0x80000000,0x7fffffff,0x80008000,0x12345678};
    constexpr U kinds[]={0,1,2,4,10,11,12,13,14,15};
    constexpr U base=0x100000;
    for(unsigned group=0;group<5;group++){
        Wide signature=0;
        for(U k=0;k<1024;k++){
            port::RecoveryLimits state;
            U ram[5]{},slots[5]{};
            U count=1+k%4;
            Context c{};c.ram=reinterpret_cast<unsigned char*>(ram);
            c.base=c.fault_pc=base;c.size=sizeof ram;c.scheduled=true;
            c.flags=(k%16)<<28;c.extra_flags=(k%3==0)?0x08000000:0;
            for(auto& v:c.r)v=(rng()&1)?special[rng()%std::size(special)]:U(rng());
            for(U j=0;j<count;j++){
                U n=rng()%15,m=rng()%15,d=rng()%15,s=rng()%15;
                U cond=(rng()%15)<<28,word{};
                switch(group){
                case 0:case 1:{
                    U op=kinds[rng()%std::size(kinds)];
                    U set=(op==10||op==11)?1:((op==2||op==4)?rng()%2:0);
                    if(op==10||op==11)d=0;
                    if(op==13||op==15)n=0;
                    word=cond|(op<<21)|(set<<20)|(n<<16)|(d<<12)|(group?(1u<<25)|(rng()&4095):m);
                    break;
                }
                case 2:word=cond|0x06800010|(n<<16)|(d<<12)|(rng()&0xfc0)|m;break;
                case 3:word=cond|0x0750f010|(n<<16)|(s<<8)|(rng()&32)|m;break;
                case 4:word=0xe7000010|(n<<16)|(((rng()&1)?15:d)<<12)|(s<<8)|(rng()&96)|m;break;
                }
                slots[j]=~0u;ram[j]=word;
            }
            auto got=port::recoverLeaf(state,c,unsupported,1,count,base,slots,
                [&](U off,U& val){val=ram[off/4];return true;},true);
            assert(got==count && c.fault_pc==base+4*count && state.slots==count);
            auto mix=[&](U v){signature=signature*65599u+v;};
            for(U v:c.r)mix(v);
            mix(c.flags);mix(c.extra_flags);
        }
        printf("group %u %016llx\n",group,(unsigned long long)signature);
    }
}
