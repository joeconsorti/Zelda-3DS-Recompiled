// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <bit>
#include <cstdint>

namespace saria::port {
// The same recoverLeaf gate as Android supplies at most four immutable
// register-only instructions. Work on a copy until the entire gap succeeds.
// There is no guest PC loop, memory access, service, stack or branch here.
struct EmergencyLeaf {
    std::array<U,4> words{};
    unsigned used{};
    bool start(){return true;}
    bool append(U op){
        if(used==words.size() || (op>>28)==15)return false;
        words[used++]=op;
        return true;
    }
    bool dual(U op){return append(op);}
    static bool step(Context& t,U word){
        U cond=word>>28, op=word&0x0fffffff;
        U n=(op>>16)&15,d=(op>>12)&15,s=(op>>8)&15,m=op&15;
        bool N=t.flags>>31,Z=t.flags&(1u<<30),C=t.flags&(1u<<29),V=t.flags&(1u<<28);
        bool tests[]={Z,C,N,V,C&&!Z,N==V,!Z&&N==V,true};
        bool run=tests[cond/2]!=bool(cond&1);
        auto* r=t.r;
        if((word&0xfff00090)==0xe7000010){ // signed dual multiply, optional exchange/accumulate
            if(n==15||s==15||m==15)return false;
            auto half=[](U v){return std::int64_t(std::int16_t(v));};
            U b=op&32?std::rotr(r[s],16):r[s];
            auto value=half(r[m])*half(b)+(op&64?-1:1)*half(r[m]>>16)*half(b>>16);
            auto narrow=[&](std::int64_t v){
                if(v<INT32_MIN||v>INT32_MAX)t.extra_flags|=1u<<27;
                return std::int32_t(v);
            };
            auto product=narrow(value);
            r[n]=d==15?U(product):U(narrow(std::int64_t(product)+std::int32_t(r[d])));
            return true;
        }
        if((op&0xff00030)==0x6800010){ // PKHBT / PKHTB
            if(n==15||d==15||m==15)return false;
            U shift=(op>>7)&31;
            if(run)r[d]=op&64
                ? (r[n]&0xffff0000)|(U(std::int32_t(r[m])>>(shift?shift:31))&65535)
                : (r[n]&65535)|((r[m]<<shift)&0xffff0000);
            return true;
        }
        if((op&0xff0f0d0)==0x750f010){ // SMMUL / SMMULR
            if(n==15||s==15||m==15)return false;
            Wide product=Wide(std::int64_t(std::int32_t(r[m]))*std::int32_t(r[s]));
            if(run)r[n]=U((product+(op&32?0x80000000ull:0))>>32);
            return true;
        }
        const bool imm=op&(1u<<25),set=op&(1u<<20);
        if(op>>26 || (!imm && ((op&0xff0)||m==15)) || n==15 || d==15)return false;
        U kind=(op>>21)&15;
        const bool compare=kind==10||kind==11;
        if(compare && (!set||d))return false;
        if(set && !compare && kind!=2 && kind!=4)return false;
        if((kind==13||kind==15)&&n)return false;
        U a=r[n], b=imm?std::rotr(op&255,2*s):r[m], v;
        switch(kind){
        case 0:v=a&b;break;
        case 1:v=a^b;break;
        case 2:case 10:v=add(t,a,~b,1,run&&set);break;
        case 4:case 11:v=add(t,a,b,0,run&&set);break;
        case 12:v=a|b;break;
        case 13:v=b;break;
        case 14:v=a&~b;break;
        case 15:v=~b;break;
        default:return false;
        }
        if(run&&!compare)r[d]=v;
        return true;
    }
    bool execute(Context& c){
        Context t=c;
        for(unsigned i=0;i<used;i++)if(!step(t,words[i]))return false;
        c=t;
        return true;
    }
};
}
