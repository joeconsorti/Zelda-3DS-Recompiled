// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../port/flight_trace.hpp"
#include <cassert>
#include <fstream>
#include <vector>
#include <thread>
using namespace saria::port::diag;
int main(int argc,char**argv){
    assert(argc==2);
    Trace t;
    static_assert(Trace::bytes<=4194304);
    t.requested(10,0x10003f5,false);
    t.requested(11,0x1000271,true);
    assert(t.triggers.exchange(0)==3 && t.fairy==1 && t.dash==1);
    std::vector<unsigned char> data(4194304);
    assert(t.snapshot(data.data(),Trace::bytes-1)==0);
    std::thread game([&]{
        for(Word n=1;n<=16000;++n)t.games.push({n*33000,n,22,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,~0u});
    });
    std::thread gpu([&]{
        for(Word n=1;n<=32000;++n){
            std::array<Word,28> row{n*8000,n};
            row[21]=3u|(512u<<8)|(31u<<18)|(9u<<23)|(1u<<27)|(13u<<28);
            t.renders.push(row);
        }
    });
    for(Word i=0;i<10;++i)assert(t.snapshot(data.data(),data.size())>0);
    game.join();gpu.join();
    for(Word i=0;i<18000;++i)t.event(i,5,1013,4,733);
    int size=t.snapshot(data.data(),data.size());
    assert(size==int(Trace::bytes));
    std::ofstream f(argv[1],std::ios::binary);
    f.write((char*)data.data(),size);assert(f);
}
