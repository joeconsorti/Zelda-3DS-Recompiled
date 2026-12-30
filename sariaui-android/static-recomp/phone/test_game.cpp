// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic programs only. Run with the same scheduler ABI as the Android game.
#include "game.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <chrono>
using namespace saria;
using namespace saria::phone;
struct State {
    std::array<U,16> cpu_registers{};
    std::array<U,64> fpu_registers{};
    U cpsr=16,fpscr=0x03c00010;
};
struct Bus {
    unsigned char data[8192]{};
    U accesses{};
    bool Access(U addr,U& value,U n,bool read) {
        ++accesses;
        if(Wide(addr)+n>sizeof(data))return false;
        if(read){value=0;std::memcpy(&value,data+addr,n);}
        else std::memcpy(data+addr,&value,n);
        return true;
    }
    bool Reservation(U,U,U&,U,bool){return false;}
};
struct DirectBus : Bus {
    unsigned char rights[2]{3,3};
    bool reserved{}, denied{};
    const unsigned char* DirectPermissions() { return reserved?nullptr:rights; }
    bool Access(U addr,U& value,U n,bool read) {
        if (denied) return false;
        return Bus::Access(addr,value,n,read);
    }
    bool Reservation(U,U,U& value,U,bool read) {
        reserved=read;
        value=7;
        return true;
    }
};
static void check_transfers() {
    // Exercise the actual prepare/link/execute path against the original,
    // including register aliases, predication, flags and cross-page transfers.
    U ops[]={0xe5801004,0xe5401003,0xe1c010b2,0xe1d020f2,0xe1d030d3,0xe1d020b2,
             0xe7801104,0xe7902104,0xe88000ee,0xe89000ee,0xe92040fe,0xe8b040fe,
             0xed801a01,0xed901a01,0xeca00a10,0xecb00a10,0xed200b10,0xed300b10,
             0x15801000,0x05801000,0xe8bd8010};
    for (U op:ops) {
        U program[]={op,0xef000009,0xef00000a};
        auto image=compile_game(program,{nullptr,nullptr,true});
        Executable reference(image.offsets,image.words);
        assert(link_transfers(image)==1);
        Executable fast(image.offsets,image.words);
        for (U addr:{128u,129u,4092u,4096u,8188u}) for (int mode=0;mode<6;++mode) {
            DirectBus a;
            for(U i=0;i<sizeof(a.data);++i) a.data[i]=static_cast<unsigned char>(i*73+19);
            if (addr+8<=sizeof(a.data)) {
                U ret=base+8;
                std::memcpy(a.data+addr+4,&ret,4);
            }
            if (mode==1) a.rights[0]=a.rights[1]=0;
            if (mode==2) a.reserved=true;
            if (mode==3) {a.rights[0]=a.rights[1]=0; a.denied=true;}
            DirectBus b=a;
            State x;
            for (U i=0;i<15;++i) x.cpu_registers[i]=0xa551e116+i;
            for (U i=0;i<32;++i) x.fpu_registers[i]=0x12342222+i;
            x.cpu_registers[15]=base;
            x.cpu_registers[0]=x.cpu_registers[13]=addr;
            x.cpu_registers[4]=1;
            x.cpsr|=mode==5?0x60000000:0x90000000;
            State y=x;
            auto execute=[&](Executable& code,State& state,DirectBus& bus){
                unsigned char* pages[]={bus.data,bus.data+4096};
                if (mode==4) pages[0]=pages[1]=nullptr;
                U ticks{},request{},target{};
                Wide slots{};
                auto status=run_game(code,state,bus,0,pages,100,ticks,request,target,&slots);
                return std::array<Wide,5>{status,ticks,request,target,slots};
            };
            const auto old=execute(reference,x,a), now=execute(fast,y,b);
            assert(old==now && x.cpu_registers==y.cpu_registers && x.fpu_registers==y.fpu_registers);
            assert(x.cpsr==y.cpsr && x.fpscr==y.fpscr && !std::memcmp(a.data,b.data,sizeof(a.data)));
            if (mode>0 && mode<5) assert(a.accesses==b.accesses);
            if (addr==128 && mode==0) assert(!b.accesses);
        }
    }
    U lock[]={0xe1901f9f,0xe5801000,0xef000009};
    auto guarded=compile_game(lock,{nullptr,nullptr,true});
    assert(link_transfers(guarded)==1);
    Executable code(guarded.offsets,guarded.words);
    DirectBus bus;
    unsigned char* pages[]={bus.data};
    State state;
    state.cpu_registers[15]=base;
    U ticks{},request{},target{};
    assert(run_game(code,state,bus,0,pages,100,ticks,request,target)==kernel_call);
    assert(bus.reserved && bus.accesses==1 && bus.data[0]==7);
    puts("Direct ARM64 transfers match original path across 630 cases; reservation guard passed");
}

// A repeatable memory microbenchmark, deliberately independent of game data,
// a particular phone, GPU speed or any frame-rate cap. Do not assert on time.
static void benchmark_transfers() {
    U loop[]={0xe5801000,0xe5802004,0xe5803008,0xe580400c,
              0xed801a04,0xed901a04,0xe88000fe,0xe89000fe,
              0xe2588001,0x1afffff5,0xef000009};
    auto image=compile_game(loop,{nullptr,nullptr,true});
    Executable before(image.offsets,image.words);
    assert(link_transfers(image)==8);
    Executable after(image.offsets,image.words);
    constexpr U iterations=100000;
    auto sample=[&](const Executable& code,bool direct) {
        DirectBus bus;
        State state;
        auto& r=state.cpu_registers;
        for (U i=1;i<8;++i) r[i]=i;
        r[8]=iterations;
        r[15]=base;
        unsigned char* pages[]={bus.data};
        U ticks{},request{},target{};
        Wide slots{},total{};
        auto start=std::chrono::steady_clock::now();
        Status result;
        do {
            result=run_game(code,state,bus,0,pages,16384,ticks,request,target,&slots);
            total+=slots;
        } while(result==timeslice);
        auto elapsed=std::chrono::steady_clock::now()-start;
        assert(result==kernel_call && request==9 && total==10*iterations+1);
        assert(r[8]==0 && r[7]==7 && bus.data[24]==7);
        assert(bus.accesses==(direct?0u:20*iterations));
        return std::chrono::duration<double,std::milli>(elapsed).count();
    };
    std::array<double,7> old{},linked{};
    for (unsigned i=0;i<old.size();++i) {
        if (i%2) linked[i]=sample(after,true);
        old[i]=sample(before,false);
        if (!(i%2)) linked[i]=sample(after,true);
    }
    std::sort(old.begin(),old.end());
    std::sort(linked.begin(),linked.end());
    std::printf("ARM64 synthetic transfers (100k loops, median of 7): %.3f ms original, %.3f ms linked, %.2fx\n",
                old[3],linked[3],old[3]/linked[3]);
}

int main(){
    benchmark_transfers();
    check_transfers();
    U words[]={
        0xe3a00000,0xe0800001,0xe2511001,0x1afffffc,0xef000032,0xe12fff1e,
        0xffffffff, // no native target
        0xe5910000,0xe5d12001,0xe5810008,0xef00000a,
        0xe6b10070,0xe6e22070,0xef000028,
        0xe088f003,0xeafffffe,0xee300a20,0xef000009,
        0xe12fff12,0xe5910000,0xef000008,
        0xe92d4010,0xe2800003,0xe8bd8010
    };
    auto m=compile_game(words,{nullptr,nullptr,true});
    assert(m.offsets[6]==~0u&&m.offsets[16]!=~0u);
    Executable exe(m.offsets,m.words);
    State s;
    Bus bus;
    auto& r=s.cpu_registers;
    unsigned char* pages[]={bus.data,nullptr};
    U ticks{},svc{},target{};
    Wide count=0,total=0;
    auto run=[&](U budget) {
        auto rc=run_game(exe,s,bus,0,pages,budget,ticks,svc,target,&count);
        total+=count;
        return rc;
    };
    r[15]=base;r[1]=1000;
    for(U i=0;;++i){
        assert(i<1000);
        auto rc=run(13);
        if(rc==kernel_call)break;
        assert(rc==timeslice&&ticks>=13);
    }
    assert(total==3002); // includes the last, untaken BNE, excludes poll retries
    assert(svc==0x32&&r[0]==500500&&r[15]==base+20);
    r[14]=base+28;r[1]=32;
    bus.data[33]=42;
    assert(run(50)==kernel_call&&svc==10&&r[0]==42*256&&r[2]==42);
    assert(bus.accesses==1&&bus.data[41]==42); // direct reads, tracked write
    r[15]=base+44;r[0]=0xffff;r[1]=11;r[2]=7;
    assert(run(20)==kernel_call&&svc==40&&r[0]==10&&r[2]==17);
    r[15]=base+56;r[8]=base;r[3]=64;
    s.fpu_registers[0]=std::bit_cast<U>(2.f);s.fpu_registers[1]=std::bit_cast<U>(3.f);
    assert(run(20)==kernel_call&&svc==9&&s.fpu_registers[0]==std::bit_cast<U>(5.f));
    assert(s.fpscr==0x03c00010);
    r[15]=base+60;assert(run(1)==timeslice&&r[15]==base+60);
    r[15]=base+72;r[2]=base+24;
    assert(run(8)==bad_target&&target==base+24);
    r[15]=base+72;r[2]=base+72;
    assert(run(7)==timeslice&&ticks==7&&r[15]==base+72);
    for(U addr:{1u,2u,4095u,4096u}){
        bus.data[addr]=12;bus.data[addr+1]=255;
        r[15]=base+76;r[1]=addr;
        U before=bus.accesses;
        assert(run(8)==kernel_call&&svc==8&&(r[0]&65535)==0xff0c&&bus.accesses==before+1);
    }
    r[15]=base+84;r[13]=120;r[14]=base+68;r[0]=100;
    assert(run(30)==kernel_call&&svc==9&&r[0]==103&&r[13]==120);
    r[15]=base+24;
    assert(run(1)==bad_target && !count);
    U code[]={0xe3a00001,0xe2800001,0xef000008};
    GameSite sites[]={{base+4,0xeffff400,"test"}};
    auto hooked=compile_game(code,{[](U){return 7u;},nullptr,true,sites});
    Executable test(hooked.offsets,hooked.words);
    r[15]=base;
    assert(run_game(test,s,bus,0,pages,100,ticks,svc,target,&count)==kernel_call);
    assert(svc==0xfff400 && r[0]==1 && r[15]==base+8 && count==2 && ticks==14);
    assert(run_game(test,s,bus,0,pages,100,ticks,svc,target,&count)==kernel_call);
    assert(svc==8 && count==1 && ticks==7);
    U split[]={0xe3a00007,0xef000031,0xef000032,0xef000033};
    GameGap gaps[]={{base+4,base+12}};
    auto segmented=compile_game(split,{nullptr,nullptr,true,{},gaps});
    Executable sections(segmented.offsets,segmented.words);
    assert(segmented.offsets[1]==~0u && segmented.offsets[2]==~0u);
    r[15]=base;
    assert(run_game(sections,s,bus,0,pages,9,ticks,svc,target,&count)==unsupported && count==1);
    r[15]=base+4;
    assert(run_game(sections,s,bus,0,pages,9,ticks,svc,target,&count)==bad_target && !count);
    r[15]=base+12;
    assert(run_game(sections,s,bus,0,pages,9,ticks,svc,target,&count)==kernel_call && svc==0x33 && count==1);
    puts("ARM64 game compiler, resumable scheduling, native FP, page reads and indirect control flow passed");
}
