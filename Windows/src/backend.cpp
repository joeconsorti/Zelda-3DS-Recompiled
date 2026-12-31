// SPDX-License-Identifier: GPL-2.0-or-later
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "backend.hpp"
#include "recovery.hpp"
#ifdef TERMINA_BOOT
#include "fresh_bindings.hpp"
#include "mm_transfers.hpp"
#endif

namespace saria::win64 {
thread_local std::vector<Decision> plan;
thread_local Decision current;
using namespace phone;
namespace {
static_assert(sizeof(void*)==8 && offsetof(Context,flags)==60 &&
              offsetof(Context,remaining)==96 && offsetof(Context,fault_pc)==104 &&
              offsetof(Context,missing_target)==260);
enum Extra : U { reverse = 64, extend, read_tls, barrier };
Status invoke(Context* p,U kind,U a,U pc) {
#ifdef TERMINA_BOOT
    if(kind==fp_mem || kind==multi)return mmTransfer(*p,kind,a,pc);
#endif
    if(kind<reverse) return phone_helper(p,kind,a,pc);
    auto& c=*p;
    U d=(a>>12)&15,n=(a>>16)&15,m=a&15;
    if(kind==barrier){std::atomic_thread_fence(std::memory_order_seq_cst);return ok;}
    if(d>=15)return fail(c,pc,invalid_input);
    if(kind==read_tls){c.r[d]=c.tls;return ok;}
    if(m>=15)return fail(c,pc,invalid_input);
    U v=c.r[m];
    if(kind==reverse) {
        switch(a&0xfff0ff0) {
        case 0x16f0f10:v=std::countl_zero(v);break;
        case 0x6bf0f30:v=__builtin_bswap32(v);break;
        case 0x6bf0fb0:v=std::rotl(__builtin_bswap32(v),16);break;
        case 0x6ff0fb0:v=U(int16_t(__builtin_bswap16(uint16_t(v))));break;
        default:return fail(c,pc,unsupported);
        }
    } else if(kind==extend) {
        v=std::rotr(v, int((a>>10)&3)*8);
        if(a&0x400000) v=(a&0x100000)?uint16_t(v):uint8_t(v);
        else v=(a&0x100000)?U(int16_t(v)):U(int8_t(v));
        if(n!=15)v+=c.r[n];
    } else return fail(c,pc,unsupported);
    c.r[d]=v;
    return ok;
}

constexpr U predicate(U cond) {
    U mask=0;
    for(U i=0;i<16;++i) {
        const bool n=i&8,z=i&4,c=i&2,v=i&1;
        bool positive[]={z,c,n,v,c&&!z,n==v,!z&&n==v,true};
        if(positive[cond/2] != bool(cond&1))mask|=1u<<i;
    }
    return mask;
}

// Win64 ABI: RBX holds Context, RCX/RDX/R8/R9 are volatile helper arguments.
// The generated code has one frame. All exits restore shadow space and RBX.
struct Emitter {
    std::vector<unsigned char> bytes;
    std::vector<std::pair<U,U>> links;
    U leave{},dynamic{},exhausted{},invalid{};
    U pos() const {return U(bytes.size());}
    void put(std::initializer_list<unsigned char> v){bytes.insert(bytes.end(),v);}
    void word(U v){for(int i=0;i<4;++i)bytes.push_back((v>>(i*8))&255);}
    void patch(U at,U target){U d=target-at-4;std::memcpy(bytes.data()+at,&d,4);}
    void to(U dest){word(dest-pos()-4);}
    void imm(U x){put({0xb8}); word(x);}
    void jump(U dest){put({0xe9});to(dest);}
    #include "fast_ops.inc.hpp"
#ifdef TERMINA_BOOT
    #include "mm_float.inc.hpp"
#endif
    void header() {
#ifdef TERMINA_BOOT
        // RSI holds the exact instruction budget, EDI the current source PC.
        // Both are nonvolatile on Win64. Save them with RBX, keeping the
        // 16-byte call alignment and the 32-byte home space for helpers.
        put({0x53,0x56,0x57,0x48,0x83,0xec,0x20,0x48,0x89,0xcb,
             0x48,0x8b,0x73,96,0xff,0xe2});
        leave=pos();put({0x48,0x89,0x73,96,0x89,0x7b,104,
                         0x48,0x83,0xc4,0x20,0x5f,0x5e,0x5b,0xc3});
#else
        put({0x53,0x48,0x83,0xec,0x20,0x48,0x89,0xcb,0xff,0xe2});
        leave=pos();put({0x48,0x83,0xc4,0x20,0x5b,0xc3});
#endif
        dynamic=pos();put({0x89,0x83});word(offsetof(Context,missing_target));
        imm(branch_request);jump(leave);
        exhausted=pos();
#ifdef TERMINA_BOOT
        put({0x48,0xff,0xc6}); // undo the underflow, as in the memory path
#else
        put({0x48,0xff,0x43,96});
#endif
        imm(limit);jump(leave);
        invalid=pos();imm(unsupported);jump(leave);
        common();
#ifdef TERMINA_BOOT
        mathHeader();
#endif
    }
    void call(U kind, U arg, U pc) {
#ifdef TERMINA_BOOT
        if(kind>=coprocessor && kind<=fp_move && scalarFloat(kind,arg))return;
#endif
        put({0x48,0x89,0xd9,0xba});word(kind);
        put({0x41,0xb8});word(arg);
        put({0x41,0xb9});word(pc);
#ifdef TERMINA_BOOT
        if(kind==host_call || kind==service){
            // Host functions can enter nested guest callbacks. Publish the
            // current budget and reload it before testing the return code.
            put({0x48,0x89,0x73,96,0x89,0x7b,104,0xe8});to(helperAt);
            put({0x48,0x8b,0x73,96,0x8b,0x7b,104,0x85,0xc0,0x0f,0x85});to(leave);
            return;
        }
#endif
        checkedCall(helperAt);
    }
    void op(U pc, const Decision& choice,std::span<const U> text) {
        U w=choice.word, a=w&0xfffffff, m=a&15, d=(a>>12)&15,n=(a>>16)&15;
        auto reg=[](U i){return static_cast<unsigned char>(4*i);};
        auto link=[&](){put({0xc7,0x43,56});word(pc+4);};
        if(choice.observed)call(host_call,0xffee10,pc);
        if(choice.kind!=~0u) {
            if(choice.kind==load_store && !choice.binding && transferOp(choice.arg,pc))return;
            call(choice.kind, choice.arg,pc);
            if(choice.binding) {put({0x8b,0x43,56});jump(dynamic);}
#ifdef TERMINA_BOOT
            else if(choice.kind==host_call && port::freshRedirect(choice.arg)){
                put({0x8b,0x83});word(offsetof(Context,continuation));jump(dynamic);
            }
#endif
            return;
        }
        if((w&0xff70f000)==0xf550f000 || a==0x320f000)return;
        if(a>>25==5) {
            if(a&0x1000000)link();
            U dest=pc+8+U(int32_t(a<<8)>>6);
            put({0xe9});links.emplace_back(pos(),(dest-base)/4);word(0);
            return;
        }
        if((a&0xff0fff0)==0x080f000){
            put({0x8b,0x43,reg(n),0x03,0x43,reg(m)});jump(dynamic);return;
        }
        U bx=a&0xffffff0;
        if(bx==0x12fff10||bx==0x12fff30||bx==0x1a0f000){
            put({0x8b,0x43,reg(m)});
            if(bx==0x12fff30)link();
            jump(dynamic);return;
        }
        if((a&0xfff0fff)==0xe1d0f70){call(read_tls,a,pc);return;}
        U barrierKind=a&0xfff0fff;
        if(barrierKind==0xe070fba||barrierKind==0xe070f95||barrierKind==0xe070f9a) {
            call(barrier,a,pc);return;
        }
        if(a>>25>=6) {
            U kind=fp_binary;
            if(a==0xef1fa10)kind=coprocessor;
            else if((a&0xfe00ed0)==0xe000a10)kind=fp_move;
            else if((a&0xf3f0f00)==0xd1f0a00)kind=fp_mem;
            else if((a&0xfbe0e50)==0xeb40a40)kind=fp_compare;
            else if((a&0xfb00e50)==0xeb00a40)kind=fp_unary;
            call(kind,a,pc);return;
        }
        if((a&0xfc000f0)==0x90){call(mul_long,a,pc);return;}
        U k=a&0xfff0ff0;
        if(k==0x6bf0f30||k==0x6bf0fb0||k==0x6ff0fb0||k==0x16f0f10){
            call(reverse,a,pc);return;
        }
        k=a&0xff003f0;
        if(k==0x6a00070||k==0x6b00070||k==0x6e00070||k==0x6f00070){
            call(extend,a,pc);return;
        }
        if((a&0xf3f0000)==0x51f0000) {
#ifdef TERMINA_BOOT
            U offset=pc-base+8+((a&0x800000)?a&4095:-(a&4095));
            if(pc>=0x61cfb4 && offset>=5361588 && !(a&0x400000) && offset/4<text.size()) {
                put({0xc7,0x43,reg(d)});word(text[offset/4]);return;
            }
#endif
            if(!transferOp(a,pc))call(load_store,a,pc);
            return;
        }
        if(a>>26)throw std::runtime_error("Unclassified compiler slot");
        // Simple data moves and constant arithmetic don't require helper calls.
        if((a&0xff00000)==0x3a00000 && d<15) {
            put({0xc7,0x43,reg(d)});word(std::rotr(a&255,2*((a>>8)&15)));return;
        }
        if((a&0xff00ff0)==0x1a00000 && m<15 && d<15){
            put({0x8b,0x43,reg(m),0x89,0x43,reg(d)});return;
        }
        if(!arithmetic(a,pc))call(alu_shift,a,pc);
    }
    void slot(U pc, const Decision& choice, bool valid, std::span<const U> text) {
#ifdef TERMINA_BOOT
        put({0xbf});word(pc);
        if(!valid){jump(invalid);return;}
        put({0x48,0x83,0xee,1,0x0f,0x82});to(exhausted);
#else
        put({0xc7,0x43,104});word(pc); // original PC on every return
        if(!valid){jump(invalid);return;}
        put({0x48,0x83,0x6b,96,1,0x0f,0x82});to(exhausted);
#endif
        U condition=choice.word>>28, skip=0;
        if(condition<8){
            constexpr unsigned char mask[]={0x40,0x20,0x80,0x10};
            put({0xf6,0x43,63,mask[condition/2],0x0f,static_cast<unsigned char>(0x84+(condition&1))});
            skip=pos();word(0);
        }else if(condition<14) {
            put({0x8b,0x4b,60,0xc1,0xe9,28});
            imm(predicate(condition));put({0x0f,0xa3,0xc8,0x0f,0x83});
            skip=pos();word(0);
        }
        op(pc,choice,text);
        if(skip)patch(skip,pos());
    }
};
}
Program::Program(std::span<const U> text, const phone::Module& android,
                 const std::unordered_map<U,U>& redirects):source(text),thumb(redirects) {
    if(text.empty() || text.size()!=plan.size() || android.offsets.size()!=text.size())
        throw std::runtime_error("Incorrect compiler input");
#ifdef TERMINA_BOOT
    // Appended translation slots have no corresponding instructions in RAM.
    // Index only calls whose fall-through has a matching translation too.
    for(auto [at,pc]:thumb){
        if(!(at&1) || at<=base || at>=0x61cfb4 || pc<0x61cfb4 || (pc&3) ||
           (pc-base)/4>=text.size() || (text[(pc-base)/4]&0xfffffff0)!=0xe12fff30)continue;
        auto next=thumb.find(at+2);
        if(next!=thumb.end() && next->second==pc+4 && !thumbCalls.emplace(pc,at).second)
            throw std::runtime_error("Ambiguous Thumb call mapping");
    }
#endif
    Emitter emitter;
    emitter.bytes.reserve(text.size()*72);
    emitter.header();
    offsets.reserve(text.size());
    for(U i=0;i<text.size();++i) {
        bool valid=android.offsets[i]!=~0u;
        offsets.push_back(valid?emitter.pos():~0u);
        emitter.slot(base+4*i,plan[i],valid,text);
    }
    emitter.slot(base+4*U(text.size()),{},false,text);
    for(auto [at,index]:emitter.links) {
        U destination=index<offsets.size()?offsets[index]:~0u;
        if(destination==~0u){
            // Preserve both the call site and the destination. Jumping
            // straight to invalid would report the caller as the hole.
            destination=emitter.pos();
            emitter.imm(base+4*index);
            emitter.jump(emitter.dynamic);
        }
        emitter.patch(at,destination);
    }
    length=emitter.bytes.size();
    auto p=static_cast<unsigned char*>(VirtualAlloc(nullptr,length,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    if(!p)throw std::runtime_error("Windows allocation failed");
    std::memcpy(p,emitter.bytes.data(),length);
    DWORD previous;
    if(!VirtualProtect(p,length,PAGE_EXECUTE_READ,&previous) ||
       !FlushInstructionCache(GetCurrentProcess(),p,length)) {
        VirtualFree(p,0,MEM_RELEASE);
        throw std::runtime_error("Windows code protection failed");
    }
    memory=p;
}
Program::~Program(){if(memory)VirtualFree(memory,0,MEM_RELEASE);}
Status Program::run(Context& c,U pc,U stop) const {
    using Enter=Status(*)(Context*,const unsigned char*);
    auto enter=reinterpret_cast<Enter>(memory);
    struct Accounting {
        Context& c;
        Wide initial;
        Wide& elapsed;
        ~Accounting(){c.dispatched=initial-c.remaining;elapsed+=c.dispatched;}
    } accounting{c,c.remaining,elapsed};
    c.missing_target=0;
    bool branched=false;
    U calls=0;
    for(;;){
        if(stop && pc==stop)return ok;
        if(pc&1) {
            auto it=thumb.find(pc);
            if(it!=thumb.end())pc=it->second;
        }
        U i=(pc-base)/4;
        Status reason=bad_target;
        if(!(pc&3) && i<offsets.size() && offsets[i]!=~0u){
            reason=enter(&c,memory+offsets[i]);
            if(reason==limit && c.scheduled)return timeslice;
            if(reason==branch_request){
                branched=true;
                pc=c.missing_target;
                c.missing_target=0;
                continue;
            }
            // Only an actual omitted slot qualifies, never a helper error.
            if(reason!=unsupported || (c.fault_pc&3) ||
               (c.fault_pc-base)/4>=offsets.size() ||
               offsets[(c.fault_pc-base)/4]!=~0u)return reason;
            pc=c.fault_pc;
        }else{
            // Expected return from a host-invoked callback.
            if(pc==0xfffffff0u){c.missing_target=pc;return bad_target;}
        }
        const U caller=c.fault_pc;
        U original=0;
#ifdef TERMINA_BOOT
        if(branched && (pc&1)){
            if(auto it=thumbCalls.find(caller);it!=thumbCalls.end())original=it->second;
            // Ordinary native binding, available even with recovery disabled.
            if(pc==port::wideReader && c.remaining<=accounting.initial &&
               port::thumbCaller(c,source,offsets,original,pc) && port::nativeWideRead(c,source)){
                c.remaining=c.remaining>5?c.remaining-5:0;
                pc=c.fault_pc;
                if(!c.remaining && pc!=stop)return timeslice;
                branched=false;
                continue;
            }
        }
#endif
        if(reason==bad_target)c.missing_target=pc;
        if(!enableRecovery || !c.scheduled || c.remaining>accounting.initial)return reason;
        Wide now=elapsed+accounting.initial-c.remaining;
        U count=recoverGap(limits,c,reason,now,source,offsets,thumb);
        const bool gap=count!=0;
        if(!count && reason==bad_target && branched &&
           calls<port::RecoveryLimits::maxCalls && limits.allowCall(now)){
            count=recoverCall(c,source,offsets,thumb,original);
            if(count){limits.recordCall(now,count);++calls;}
        }
        if(diagnostics)diagnostics->add(count?port::RenderJournal::Recovery:port::RenderJournal::Draw,
            count?(gap?"ARM gap resumed":"leaf resumed"):(reason==unsupported?"unhandled gap":"missing target"),
            0,~0u,~0u,caller,pc,count,count?0:int(reason));
        if(!count)return reason;
        c.remaining-=count;
        c.svc=0;
        pc=c.fault_pc;
        if(!c.remaining && pc!=stop)return timeslice;
        branched=false;
    }
}
}
