// SPDX-License-Identifier: GPL-2.0-or-later
// Windows x64 MM emitter. Synthetic inputs only, no game content.
#include "backend.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <random>

using namespace saria;
using namespace saria::phone;
using namespace saria::win64;

static void checkFloat(){
    struct Op{U kind,code;};
    constexpr Op ops[]={
        {fp_unary,0xeb00a40},{fp_unary,0xeb00ac0},{fp_unary,0xeb10a40},
        {fp_binary,0xe200a00},{fp_binary,0xe200a40},{fp_binary,0xe300a00},
        {fp_binary,0xe300a40},{fp_binary,0xe800a00},{fp_binary,0xe000a00},
        {fp_binary,0xe000a40},{fp_compare,0xeb40a40},{fp_compare,0xeb50a40},
        {fp_move,0xe000a10},{fp_move,0xe100a10},{coprocessor,0xef1fa10},
        {fp_move,0xc400a10},{fp_binary,0xe300b00}
    };
    std::mt19937 rng(6811);
    std::vector<U> text;
    plan.clear();
    for(int j=0;j<128;++j)for(auto op:ops){
        U a=op.code;
        if(op.kind!=coprocessor){
            a|=rng()&0x40f02f;
            if(op.kind!=fp_unary && op.kind!=fp_compare)a|=rng()&0xf0080;
        }
        text.push_back(0xe0000000|a);
        plan.push_back({text.back(),op.kind,a});
    }
    text.push_back(0xe1a00000);plan.push_back({text.back()});
    Module module;module.offsets.resize(text.size());
    Program program(text,module,{});
    const U edges[]={0,0x80000000,1,0x807fffff,0x7f800000,0xff800000,
                     0x7f800023,0xffe12345,0x3f800000,0x7f7fffff};
    unsigned trials=0;
    for(U i=0;i+1<text.size();++i)for(int j=0;j<64;++j){
        Context a{};
        a.fp_mode=(j%4)<<24;
        a.remaining=1;
        for(auto& v:a.fp)v=j<32?edges[rng()%std::size(edges)]:U(rng());
        for(auto& v:a.r)v=rng();
        a.fp_flags=rng()&0xf0000000;
        Context b=a;
        auto pc=base+4*i;
        Status want=phone_helper(&a,plan[i].kind,plan[i].arg,pc);
        Status got=program.run(b,pc);
        assert(got==(want==ok?limit:want));
        assert(!b.remaining&&b.dispatched==1&&b.fault_pc==pc+(want==ok?4:0));
        assert(a.flags==b.flags&&a.fp_flags==b.fp_flags&&a.fp_mode==b.fp_mode);
        if(std::memcmp(a.fp,b.fp,sizeof a.fp)){
            for(int k=0;k<32;++k)if(a.fp[k]!=b.fp[k])fprintf(stderr,"kind %u arg %08x mode %08x d%d want %08x got %08x\n",plan[i].kind,plan[i].arg,b.fp_mode,k,a.fp[k],b.fp[k]);
        }
        assert(!std::memcmp(a.r,b.r,sizeof a.r)&&!std::memcmp(a.fp,b.fp,sizeof a.fp));
        ++trials;
    }
    printf("%u floating point cases passed\n",trials);
}

static void checkBudget(){
    // A native callback uses the same context to run a nested guest
    // instruction, then resumes the original stream at its next slot.
    std::vector<U> code={0xe1a00000,0xe3a00042,0xe1a00000,0xe3a01007,0xe12fff1e};
    plan.clear();for(U op:code)plan.push_back({op});
    plan[0].kind=host_call;plan[0].arg=123;
    Module module;module.offsets.resize(code.size());
    Program program(code,module,{});
    Context c{};
    c.r[14]=0xfffffff0;c.remaining=4;c.opaque=&program;
    c.native_call=[](Context& c,U a,U pc){
        assert(a==123&&pc==base&&c.fault_pc==base&&c.remaining==3);
        auto result=static_cast<Program*>(c.opaque)->run(c,base+12);
        assert(result==bad_target && c.r[1]==7 && c.remaining==1);
        c.missing_target=0;
        return ok;
    };
    auto result=program.run(c,base);
    assert(result==limit&&c.r[0]==66&&c.dispatched==4&&!c.remaining&&c.fault_pc==base+8);
    c.scheduled=true;
    result=program.run(c,base+4);
    assert(result==timeslice&&c.dispatched==0&&!c.remaining&&c.fault_pc==base+4);
    c.scheduled=false;c.remaining=2;
    c.native_call=[](Context&,U,U){return host_failure;};
    result=program.run(c,base);
    assert(result==host_failure&&c.remaining==1&&c.fault_pc==base);
    puts("Nested callback, return sentinel, exhausted budget and failed host call passed.");
}
int main(){checkFloat();checkBudget();}
