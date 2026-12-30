// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include "native.hpp"
#include <cstddef>
#include <cmath>
namespace saria::phone {
static_assert(offsetof(Context,flags)==60 && offsetof(Context,remaining)==96 &&
              offsetof(Context,fault_pc)==104 && offsetof(Context,missing_target)==260 && offsetof(Context,fp_mode)==240);
static_assert(offsetof(Context,dispatched)==304);
static_assert(offsetof(Context,ranges)==344 && sizeof(NativeRange)==16 &&
              offsetof(NativeRange,first)==8 && offsetof(NativeRange,length)==12 &&
              NativeRange::count==512); // .Luniform in bridge.S
static_assert(host_call==19); // bridge.S restores the host FP environment
static Shift shifted(U k,bool immediate,U v,U amt,U carry) {
#define CASE(i) case i:return immediate?shift<i,true>(v,amt,carry):shift<i,false>(v,amt,carry)
    switch(k){CASE(0);CASE(1);CASE(2);CASE(3);}
#undef CASE
    return {};
}
template<class F> static bool fp(Context& c,U h,U a) {
    U d=(a>>12&15)*2+(a>>22&1),n=(a>>16&15)*2+(a>>7&1),m=(a&15)*2+(a>>5&1);
    if(h==fp_compare) {
        if(sizeof(F)==8&&((d|m)&1))return false;
        F x=fp_read<F>(c,d),y=a&65536?F(0):fp_read<F>(c,m);
        c.fp_flags=x<y?0x80000000:x==y?0x60000000:x>y?0x20000000:0x30000000;
    } else if(h==fp_binary) {
        if(sizeof(F)==8&&((d|n|m)&1))return false;
        F x=fp_read<F>(c,n),y=fp_read<F>(c,m),z;
        switch(a&0xfb00e50) {
        case 0xe200a00:z=x*y;break;
        case 0xe200a40:z=-(x*y);break;
        case 0xe300a00:z=x+y;break;
        case 0xe300a40:z=x-y;break;
        case 0xe800a00:z=x/y;break;
        default:{
            volatile F product=fp_normalize(c,x*y);
            F acc=fp_read<F>(c,d);
            z=(a&0x100000?-acc:acc)+(a&64?-product:product);break;
        }}
        fp_write(c,d,z);
    } else {
        U k=a&0xfbf0ed0;
        if(k==0xeb80a40||k==0xeb80ac0) {
            if(sizeof(F)==8&&d%2)return false;
            fp_write(c,d,k==0xeb80ac0?F(int(c.fp[m])):F(c.fp[m]));return true;
        }
        if(sizeof(F)==8&&m%2)return false;
        F x=fp_read<F>(c,m);
        if(k==0xebc0ac0||k==0xebd0ac0)c.fp[d]=k==0xebc0ac0?fp_truncate<false>(x):fp_truncate<true>(x);
        else if(k==0xeb70ac0) {
            if(sizeof(F)==4&&d%2)return false;
            if constexpr(sizeof(F)==4)fp_write<double>(c,d,x);
            else fp_write<float>(c,d,x);
        } else {
            if(sizeof(F)==8&&d%2)return false;
            if(k==0xeb10ac0) fp_write(c,d,std::sqrt(x));
            else {
                c.fp[d]=c.fp[m];
                if(sizeof(F)==8)c.fp[++d]=c.fp[m+1];
                if(k==0xeb00ac0)c.fp[d]&=0x7fffffff;
                if(k==0xeb10a40)c.fp[d]^=0x80000000;
            }
        }
    }
    return true;
}
// Selected by the compiler. No instruction fetch, control-flow discovery or
// generation is permitted here. 7 requests a checked native branch in bridge.S.
extern "C" Status phone_helper(Context* p,U h,U a,U pc) {
    Context& c=*p;
    auto r=c.r;
    auto reg=[&](U i){return i==15?pc+8:r[i];};
    auto bad=[&](){return fail(c,pc,bad_memory);};
    auto invalid=[&](){return fail(c,pc,invalid_input);};
    U d=a>>12&15,n=a>>16&15,m=a&15,t=a>>8&15,carry=c.flags>>29&1;
    bool s=a&0x100000,wb=a&0x200000,b=a&0x400000,up=a&0x800000,pre=a&0x1000000;
    auto range=[&](U addr,U size){
        return c.access ? Wide(addr)+size<=(Wide(1)<<32) :
            memorySpan(c,addr,size)!=nullptr;
    };
    auto io=[&](U addr,U& v,U width,bool load){
        return c.access?c.access(c.opaque,addr,v,width,load):transfer(c,addr,v,width,load);
    };
    switch(h) {
    case reject:return fail(c,pc,unsupported);
    case trap:return fail(c,a,c.scheduled?timeslice:limit);
    case host_call:
        // Keep the compiled game on its current stack across an Android
        // call. Ordinary SDK returns resume at the code emitted after BLR.
        c.exclusive_width=0;
        c.fault_pc=pc;c.svc=a;
        return c.native_call?c.native_call(c,a,pc):host_failure;
    case service:
        if(c.scheduled){c.svc=a;return fail(c,pc,kernel_call);}
        c.exclusive_width=0;
        return c.service&&c.service(c.opaque,a,r)?ok:fail(c,pc,host_failure);
    case fence:
        if(c.reservation)c.reservation(c.opaque,0,0,r[0],0,false);
        c.exclusive_width=0;break;
    case status_reg:
        if((a&0xffffff0)==0x128f000) {
            c.flags=reg(m)&0xf0000000;c.extra_flags=(c.extra_flags&0xf0000)|(reg(m)&0x8000000);
        }else if(d<15)r[d]=c.flags|c.extra_flags|16;
        else return invalid();
        break;
    case swap_ex:
        if((a&0xfe00000)==0x1a00000){
            // Single-owner native memory only, matching exclusive() in runtime.hpp.
            U address=r[n];
            if(c.access || c.reservation || (address&7) || !memorySpan(c,address,8))return bad();
            c.permissions=nullptr;
            U lo{},hi{};
            if(!transfer(c,address,lo,4,true)||!transfer(c,address+4,hi,4,true))return bad();
            if(s){
                c.exclusive_addr=address;c.exclusive_width=8;
                r[d]=c.exclusive_value=lo;r[d+1]=c.exclusive_high=hi;
            }else{
                bool match=c.exclusive_width==8 && c.exclusive_addr==address &&
                    lo==c.exclusive_value && hi==c.exclusive_high;
                c.exclusive_width=0;
                if(match){transfer(c,address,r[m],4,false);transfer(c,address+4,r[m+1],4,false);}
                r[d]=!match;
            }
            break;
        }
        // A reservation may alias any page. Keep the monitor in the path
        // for the rest of this slice, even for a same-value store.
        c.permissions=nullptr;
        if(c.reservation) {
            if(!c.reservation(c.opaque,r[n],(a&0x600000)?2:4,r[d],s?0:reg(m),s))return bad();
        }else if(!exclusive(c,r[n],(a&0x600000)?2:4,r[d],s?0:reg(m),s))return bad();
        break;
    case alu_shift:{
        Shift operand;
        if(a&0x2000000) {
            U v=std::rotr(a&255,2*t);operand={v,t?v>>31:carry};
        }else operand=shifted(a>>5&3,!(a&16),reg(m),a&16?reg(t):a>>7&31,carry);
        U x=reg(n),y=operand.value,v{},code=a>>21&15;
        switch(code) {
        case 0:case 8:v=x&y;break;
        case 1:case 9:v=x^y;break;
        case 12:v=x|y;break;
        case 13:v=y;break;
        case 14:v=x&~y;break;
        case 15:v=~y;break;
        default:{
            if(code==3||code==7)std::swap(x,y);
            bool sub=code!=4&&code!=5&&code!=11;
            v=add(c,x,sub?~y:y,code>=5&&code<=7?carry:U(sub),s);
            if(code<8)r[d]=v;
            return ok;
        }}
        if(s)c.flags=nz(v)|(operand.carry<<29)|(c.flags&0x10000000);
        if(code!=8&&code!=9)r[d]=v;
        break;
    }
    case multi:{
        U count=std::popcount(a&65535),delta=4*count;
        U addr=r[n]+(up?4*U(pre):4*U(!pre)-delta);
        if(!range(addr,delta))return bad();
        for(U i=0;i<16;++i)if(a&(1u<<i)) {
            if(!io(addr,i==15?c.missing_target:r[i],4,s))return bad();
            addr+=4;
        }
        if(wb)r[n]+=up?delta:-delta;
        if(a&32768)return Status(7);
        break;
    }
    case load_store:{
        U offset,width;
        bool sign=false,pair=false;
        if(a>>26) {
            width=b?1:4;
            offset=a&0x2000000?shifted(a>>5&3,true,reg(m),a>>7&31,carry).value:a&4095;
        }else {
            offset=b?((a>>4&240)|m):reg(m);
            width=a&32?2:1;
            pair=!s&&(a&64);sign=s&&(a&64);
            if(pair){if(d>=14||d%2)return invalid();s=!(a&32);}
        }
        U next=reg(n)+(up?offset:-offset),addr=pre?next:reg(n);
        if((wb||!pre)&&n==15)return invalid();
        if(pair) {
            if((addr&3)||!range(addr,8))return bad();
            if(!io(addr,r[d],4,s)||!io(addr+4,r[d+1],4,s))return bad();
        }else {
            if(!io(addr,d==15?c.missing_target:r[d],width,s))return bad();
            if(sign)r[d]=width==1?std::int8_t(r[d]):std::int16_t(r[d]);
        }
        if(wb||!pre)r[n]=next;
        if(d==15)return Status(7);
        break;
    }
    case mul_long:{
        if(!up) {
            r[n]=r[m]*r[t]+(wb?r[d]:0);
            if(s)c.flags=nz(r[n])|(c.flags&0x30000000);
        }else {
            Wide v=b?Wide(std::int64_t(int(r[m]))*int(r[t])):Wide(r[m])*r[t];
            if(wb)v+=(Wide(r[n])<<32)|r[d];
            r[d]=U(v);r[n]=U(v>>32);
            if(s)c.flags=(r[n]&0x80000000)|(v?0:0x40000000)|(c.flags&0x30000000);
        }
        break;
    }
    case dsp:{
        if((a&0xff00090)==0x7000010){
            if(n==15 || m==15 || t==15)return invalid();
            // SMUAD/SMUSD/SMLAD/SMLSD, including exchanged halfwords.
            // Q is sticky for overflow at either of the two additions.
            U left=r[m], right=(a&32)?std::rotr(r[t],16):r[t];
            auto lo=[](U x){return std::int32_t(std::int16_t(x));};
            auto add=[&](U x,U y){
                U sum=x+y;
                if((x^sum)&(y^sum)&0x80000000u)c.extra_flags|=0x08000000u;
                return sum;
            };
            U low=lo(left)*lo(right), high=lo(left>>16)*lo(right>>16);
            U pair=(a&64)?low-high:add(low,high);
            r[n]=d==15?pair:add(pair,r[d]);
            break;
        }
        // QSUB8 saturates four signed lanes independently and leaves flags intact.
        if((a&0xff00ff0)==0x6200ff0){
            U value=0;
            for(unsigned shift=0;shift<32;shift+=8){
                int diff=int(int8_t(r[n]>>shift))-int(int8_t(r[m]>>shift));
                value|=U(uint8_t(std::clamp(diff,-128,127)))<<shift;
            }
            r[d]=value;break;
        }
        if((a&0xfe00030)==0x6e00010) {
            int x=int(shifted(a&64?2:0,true,r[m],a>>7&31,0).value);
            r[d]=x<0?0:std::min(U(x),(1u<<(a>>16&31))-1);
            if(r[d]!=U(x))c.extra_flags|=0x8000000;
        }else if((a&0xff00030)==0x6800010) {
            U mask=a&64?0xffff0000:65535;
            r[d]=(reg(n)&mask)|(shifted(a&64?2:0,true,r[m],a>>7&31,0).value&~mask);
        }else if((a&0xff00ff0)==0x6600ff0) {
            U v=0;
            for(U i=0;i<4;++i) {
                U x=reg(n)>>(8*i)&255,y=r[m]>>(8*i)&255;
                v|=(x>y?x-y:0)<<(i*8);
            }
            r[d]=v; // UQSUB8 saturates each lane and leaves GE unchanged.
        }else {
            if(n==15)return invalid();
            U x=std::int16_t(r[m]>>(a&32?16:0))*std::int16_t(reg(t)>>(a&64?16:0)),y=(a&0x600000)?0:r[d];
            if((~(x^y)&(x^(x+y)))>>31)c.extra_flags|=0x8000000;
            r[n]=x+y;
        }
        break;
    }
    case coprocessor:
        if(a==0xef1fa10)c.flags=c.fp_flags;
        else {
            if(d==15||(r[d]&0xf79f00))return invalid();
            c.fp_mode=r[d]&0x3c00000;c.fp_flags=r[d]&0xf0000000;
        }
        break;
    case fp_move:{
        bool pair=a>>24==12;
        U start=pair?2*m+(a>>5&1):2*n+(a>>7&1);
        if(d==15||(pair&&(n==15||start==31)))return invalid();
        for(U i=0;i<=U(pair);++i) {
            U& cpu=r[i?n:d];U& f=c.fp[start+i];
            if(s)cpu=f;else f=cpu;
        }
        break;
    }
    case fp_mem:{
        U first=2*d+U(b),off=4*(a&255),count=pre&&!wb?1+(a>>8&1):a&255;
        U addr=reg(n)+(pre?(up?off:-off):0);
        if(!count||first+count>32||(wb&&n==15))return invalid();
        if((addr&3)||!range(addr,count*4))return bad();
        for(U j=0;j<count;++j)if(!io(addr+j*4,c.fp[first+j],4,s))return bad();
        if(wb)r[n]+=up?off:-off;
        break;
    }
    case fp_binary:case fp_unary:case fp_compare:
        if(!(a&256?fp<double>(c,h,a):fp<float>(c,h,a)))return invalid();
        break;
    default:return invalid();
    }
    return ok;
}
}
