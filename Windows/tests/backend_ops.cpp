// SPDX-License-Identifier: GPL-2.0-or-later
// Differential test of the Win64 compiler against the original scalar
// helpers. No external data or game files needed.
#include "backend.hpp"
#include <cstdio>
#include <random>
#include <array>
#include <cassert>
using namespace saria;
using namespace saria::phone;
using namespace saria::win64;
static bool condition(U cond,U flags){
    bool n=flags>>31,z=flags>>30&1,c=flags>>29&1,v=flags>>28&1;
    bool positive[]={z,c,n,v,c&&!z,n==v,!z&&n==v,true};
    return positive[cond/2]!=bool(cond&1);
}
int main(){
    std::mt19937 gen(20261229);
    std::vector<U> text;
    auto addOp=[&](U word,bool mem){
        text.push_back(word);
        plan.push_back({word,mem?U(load_store):~0u,word&0xfffffff});
    };
    for(U i=0;i<18000;i++){
        U code=gen()%16;
        U s=code>=8&&code<12?1:gen()%2;
        U d=code>=8&&code<12?0:gen()%15;
        U operand=i%2?0x2000000|(gen()&4095):((gen()&127)<<5)|(gen()%16);
        addOp((gen()%15<<28)|(code<<21)|(s<<20)|(gen()%16<<16)|(d<<12)|operand,false);
    }
    for(U i=0;i<5000;i++){
        U op=(i%2?0x5900000:0x14000b0)|(gen()%15<<28)|(gen()%15<<12);
        if(i%2)op|=(gen()&0x50003f);
        else op|=(gen()&0x10000f)|((i%3==0)?0x100040:0);
        addOp(op,true);
    }
    addOp(0xe1a00000,false);
    Module mod;mod.offsets.resize(text.size());
    Program program(text,mod,{});
    unsigned trials=0;
    for(U i=0;i+1<text.size();i++)for(int j=0;j<16;j++){
        Context a{},b{};
        std::array<unsigned char,64> x{},y{};
        for(auto& byte:x)byte=gen();
        y=x;
        for(auto& r:a.r)r=gen();
        const U word=text[i],pc=base+4*i;
        bool mem=plan[i].kind==load_store;
        if(mem)a.r[0]=base+gen()%72;
        a.flags=U(j)<<28;
        a.ram=x.data();a.size=64;a.base=base;a.remaining=1;
        a.exclusive_width=4;a.exclusive_addr=base+16;
        b=a;b.ram=y.data();
        Status reference=ok;
        if(condition(word>>28,a.flags))
            reference=phone_helper(&a,mem?load_store:alu_shift,word&0xfffffff,pc);
        Status actual=program.run(b,pc);
        if(actual!=(reference==ok?limit:reference)||b.remaining||
           b.fault_pc!=pc+(reference==ok?4:0)||b.dispatched!=1||a.flags!=b.flags||
           a.exclusive_width!=b.exclusive_width||x!=y||std::memcmp(a.r,b.r,sizeof a.r)){
            printf("Mismatch %08x condition %d at %08x flags %08x %08x status %u %u\n",
                   word,j,pc,a.flags,b.flags,reference,actual);return 1;
        }
        ++trials;
    }
    printf("%u scalar cases passed\n",trials);
}
