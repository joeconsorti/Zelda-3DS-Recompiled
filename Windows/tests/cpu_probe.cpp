// SPDX-License-Identifier: GPL-2.0-or-later
#include "backend.hpp"
#include "recovery.hpp"
#include "startup.hpp"
#include <cstdio>
#include <sstream>
#ifdef TERMINA_BOOT
#include "fresh_bindings.hpp"
#include "display_start.hpp"
#include "mm_boot.hpp"
#else
#include "offline/module.hpp"
#endif
using namespace saria;
static thread_local port::RenderJournal startupLog;
extern "C" __declspec(dllexport) size_t recoveryReport(char* dest,size_t capacity) try {
    auto rows=startupLog.snapshot();
    if(rows.size()>=capacity)return 0;
    std::memcpy(dest,rows.c_str(),rows.size()+1);
    return rows.size();
} catch(...){return 0;}
extern "C" __declspec(dllexport) int probe(const char* image,size_t bytes,const char* compiled,
                                           size_t size,const char* mapping) try {
#ifdef TERMINA_BOOT
    if(bytes!=5967872 || size!=5396932)return 0;
#else
    if(bytes!=4567040 || size!=3971496)return 0;
#endif
    std::vector<U> text(size/4);
    std::memcpy(text.data(),compiled,size);
    win64::plan.assign(text.size(),{});
    std::unordered_map<U,U> redirects;
    U literals=0;
#ifdef TERMINA_BOOT
    std::istringstream input(mapping);
    U a,b;
    while(input>>a>>b){
        if(!(a&1) || a>=0x1000000 || (b&3) || b<0x61cfb4 ||
           (b-phone::base)/4>=text.size() || !redirects.emplace(a,b).second)return 0;
    }
    if(!input.eof() || redirects.empty())return 0;
    phone::GameOptions opts{};
    opts.flat_image=true;
    opts.flat_literal_count=&literals;
    opts.native_import=port::freshLookup;
    opts.uniform_import=port::SetUniforms;
    opts.native_site=port::freshSite;
    opts.redirect_site=port::freshRedirect;
    port::nativeDisplay(text);
    auto module=phone::compile_game(text,opts);
#else
    U linked=0;
    auto module=buildModule(text,literals,linked);
#endif
    win64::Program program(text,module,redirects);
    std::printf("Win64, %u mapped slots, %llu native bytes\n",module.count,
                (unsigned long long)program.bytes());
    if(module.count !=
#ifdef TERMINA_BOOT
        1321531u
#else
        976294u
#endif
    )return 0;
    if(!win64::recoveryTest())throw std::runtime_error("Recovery validation failed");
    program.diagnostics=&startupLog;
    win64::Startup boot;
    auto c=boot.initialize(image,bytes);
    c.remaining=0;
    if(program.run(c,phone::base)!=timeslice || c.fault_pc!=phone::base)return 0;
    if(program.run(c,phone::base+2)!=bad_target || program.run(c,0xfff00000)!=bad_target)return 0;
    c.remaining=30000000;
#ifdef TERMINA_BOOT
    auto status=win64::mmStartup(boot,c,program,U(bytes));
    std::printf("MM constructors entered: %u\n",boot.ctors);
#else
    boot.program=&program;
    auto status=program.run(c,phone::base);
#endif
    std::printf("Entry reached status %u at %08x, request %08x after %llu steps, %u host services completed\n",
                U(status),c.fault_pc,c.svc,(unsigned long long)(30000000-c.remaining),boot.count);
#ifdef TERMINA_BOOT
    bool pass=boot.first==port::InitEvents && boot.firstPC==0x1081d4 && boot.count>=5 &&
        status==timeslice && c.svc==port::AppStart && c.fault_pc==0x1043d4 &&
        c.r[0]==0 && c.r[14]==0x104334 && boot.ctors==144 && c.remaining;
    // Exercise the exact Thumb veneer and bounded writer from the Android
    // project's formatter diagnostic independently of the startup check.
    win64::Startup format;
    c=format.initialize(image,bytes);
    constexpr U st=0xffffcb8, args=0x700000, source=args+32, out=args+160;
    constexpr char msg[]="clock";
    auto& ram=format.ram;
    ram.put(st+4,0x100a3d);ram.put(st+8,args+8);
    ram.put(args+8,out);ram.put(args+12,out+64);ram.put(args,source);
    std::memcpy(ram.at(source,sizeof(msg)),msg,sizeof(msg));
    c.r[0]=st;c.r[1]=0x73;c.r[2]=args;c.r[13]=0xffffc98;c.r[14]=0x100010;
    status=program.run(c,0x38e958);
    bool formatted=status==timeslice && c.fault_pc==0x100010 && c.r[13]==0xffffc98 &&
        c.r[0]==1 && ram.get(st+32)==5 && ram.get(args+8)==out+5 &&
        !std::memcmp(ram.at(out,5),msg,5);
    std::printf("Thumb formatting test %s (pc %08x)\n", formatted?"passed":"failed",c.fault_pc);
    pass=pass && formatted;
    // The narrow string probe never touches the indirect UTF-16 reader.
    // Exercise a decimal conversion via the wide wrapper too. Keep test
    // recoveries out of the player's diagnostic report.
    program.diagnostics=nullptr;
    c=format.initialize(image,bytes);
    constexpr char16_t pattern[]=u"%d", expected[]=u"12345";
    std::memcpy(ram.at(source,sizeof pattern),pattern,sizeof pattern);
    ram.put(args,out);ram.put(args+4,out+64);ram.put(args+8,12345);
    c.r[0]=source;c.r[1]=args;c.r[2]=args+8;c.r[3]=0x100429;
    c.r[13]=0xffffc98;c.r[14]=0xcafebabe;c.remaining=10000;
    status=program.run(c,0x100403,0xcafebabe);
    constexpr U produced=sizeof(expected)-sizeof(char16_t);
    bool wide=status==ok && !c.missing_target && c.r[13]==0xffffc98 &&
        ram.get(args)==out+produced && !std::memcmp(ram.at(out,produced),expected,produced);
    std::printf("Wide decimal formatting test %s (pc %08x)\n",wide?"passed":"failed",c.fault_pc);
    pass=pass && wide;
#else
    bool pass=boot.first==port::StartRegions && boot.firstPC==0x41652c && boot.count>=4 &&
        status==timeslice && c.svc==port::AppStart && c.fault_pc==0x416194 && c.remaining;
    win64::Startup constructors;
    c=constructors.initialize(image,bytes);
    c.remaining=1000000;
    constexpr U sentinel=0xabcdef00;
    c.r[14]=sentinel;
    status=program.run(c,0x4c9778,sentinel);
    std::printf("Constructor status %u at %08x, request %08x, target %08x, %llu steps, %u duplicates\n",
              U(status),c.fault_pc,c.svc,c.missing_target,(unsigned long long)(1000000-c.remaining),constructors.duplicates);
    pass=pass && status==ok && c.r[13]==port::Memory::stackTop && constructors.duplicates==1 &&
         c.remaining==1000000-35611 && c.fault_pc==0x4c97ac;
#endif
    std::fflush(stdout);
    return pass;
} catch(const std::exception& e) {std::fprintf(stderr,"Backend: %s\n",e.what());return 0;}
