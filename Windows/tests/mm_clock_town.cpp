// SPDX-License-Identifier: GPL-2.0-or-later
#include "mm_waits.hpp"
#include "mm_transfers.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <random>

using namespace saria;
using namespace saria::phone;
static_assert(desktop::mmSdkYield(0x197414,100000));
static_assert(desktop::mmSdkYield(0x1407ac,100000));
static_assert(!desktop::mmSdkYield(0x197414,0));
static_assert(!desktop::mmSdkYield(0x197414,100001));
static_assert(!desktop::mmSdkYield(0x197418,100000));

int main(){
    std::mt19937 rng(12345);
    std::array<NativeRange,NativeRange::count> rx{},ry{};
    // Put a bucket boundary in the middle of a mapped allocation.
    constexpr U start=0x1fff80,pc=0x1ffff8;
    std::array<unsigned char,256> x{},y{};
    rx[1]=rx[2]={x.data(),start,256};
    ry[1]=ry[2]={y.data(),start,256};
    int succeeded=0,failed=0,branched=0;
    for(int i=0;i<120000;++i){
        Context a{};
        for(auto& r:a.r)r=rng();
        for(auto& r:a.fp)r=rng();
        for(auto& v:x)v=rng();
        y=x;
        const U kind=i%2?fp_mem:multi,n=rng()%(kind==multi?15:16);
        const U address=start+(rng()%72)*4-16+(i%9==0);
        if(n<15)a.r[n]=address;
        U op=(rng()&0x1f00000)|(n<<16);
        if(kind==multi){
            op=(op&~0x400000)|(rng()&65535)|1;
            if(!(op&0x100000))op&=~32768u;
        }else op|=(rng()&0xf100)|(rng()%37);
        if(i%13==0){a.exclusive_width=4;a.exclusive_addr=address;}
        Context b=a;
        a.ranges=rx.data();b.ranges=ry.data();
        auto expected=phone_helper(&a,kind,op,pc);
        auto got=win64::mmTransfer(b,kind,op,pc);
        assert(expected==got&&x==y&&a.missing_target==b.missing_target);
        assert(a.exclusive_width==b.exclusive_width&&a.fault_pc==b.fault_pc);
        assert(!std::memcmp(a.r,b.r,sizeof a.r)&&!std::memcmp(a.fp,b.fp,sizeof a.fp));
        if(got==ok)++succeeded;else if(got==branch_request)++branched;else ++failed;
    }
    assert(succeeded&&branched&&failed);
    printf("Matched %d transfers, %d returns, %d rejected operations.\n",succeeded,branched,failed);
}
