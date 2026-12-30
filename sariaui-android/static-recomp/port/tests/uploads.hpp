// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../platform.hpp"
#include <cassert>

namespace saria::port {
// Exercise the original compiled SDK routines in a separate host process.
// Cross-check rollover, optional application callbacks and adjacent words.
inline void checkDisplayTicks(Platform& app){
    constexpr U start=Platform::displayOwner+0x150;
    auto word=[&](U offset){return app.ram.get(start+offset);};
    unsigned cases=0;
    for(U screen=0;screen<2;++screen){
        const U wrapper=Platform::displayEntries[screen];
        app.displayCallbacks[screen+2]=wrapper;
        const U offset=4+screen*4;
        for(U handler:{0u,0x47d864u}){ // confirmed BX LR
            for(U initial:{0u,1u,42u,0x7ffffffdu,0x7ffffffeu,0x7fffffffu,
                           0x80000000u,0x80000001u,0xfffffffeu,0xffffffffu}){
                auto reset=[&]{
                    for(U i=0;i<24;i+=4)app.ram.put(start+i,0x1200+i);
                    app.ram.put(start+offset,initial);
                    app.ram.put(start+offset+8,handler);
                };
                reset();
                U result{};
                assert(app.callback(app.main,wrapper,screen+2,result));
                assert(result==word(offset));
                unsigned char expected[24];
                std::memcpy(expected,app.ram.at(start,24),24);
                reset();
                assert(app.notifyDisplay(app.main,screen));
                assert(!std::memcmp(expected,app.ram.at(start,24),24));
                ++cases;
            }
        }
    }
    std::printf("Checked %u native display notifications against compiled callbacks\n",cases);
}
// Call the actual offline game entry and compare with the scalar import.
// The sentinel LR makes the bridge return immediately after the copy.
inline void checkUploads(Platform& app){
    constexpr U entry=0x307c94,stop=0xfffffff0,last=Memory::base+Memory::bytes;
    constexpr U first=0x900000;
    for(unsigned i=0;i<1600;++i){
        *app.ram.at(first+i,1)=static_cast<unsigned char>(13*i+3);
        *app.ram.at(last-1600+i,1)=static_cast<unsigned char>(17*i+7);
    }
    unsigned cases=0;
    auto test=[&](U row,U count,U address,bool fast=true){
        float destination[98][4];
        std::memset(destination,0xa5,sizeof(destination));
        std::memset(app.uniforms,0xa5,sizeof(app.uniforms));
        auto c=app.main;
        for(U i=0;i<15;++i)c.r[i]=0x11223300|i;
        c.r[1]=row;c.r[2]=count;c.r[3]=address;c.r[14]=stop;
        c.flags=(cases&15)<<28;
        c.exclusive_width=4;
        c.opaque=&app;c.native_call=Platform::nativeCall;c.remaining=100;
        c.uniform_rows=fast?destination+1:nullptr;
        auto reference=c;
        reference.svc=SetUniforms;
        const bool valid=app.dispatch(reference);
        const auto status=saria_start(&c,entry);
        assert(status==(valid?bad_target:host_failure));
        assert(c.flags==reference.flags && c.exclusive_width==0);
        assert(!std::memcmp(c.r,reference.r,sizeof(c.r)));
        assert(c.uniform_copies==U(valid && fast));
        if(valid)assert(c.missing_target==stop);
        if(!valid || !fast)assert(c.svc==SetUniforms && c.fault_pc==entry);
        if(fast)assert(!std::memcmp(destination+1,app.uniforms,sizeof(app.uniforms)));
        for(auto i:{0u,97u})for(float x:destination[i])assert(std::bit_cast<U>(x)==0xa5a5a5a5);
        ++cases;
    };
    for(U row=0;row<96;++row){
        for(U count=0;count<=96-row;++count)test(row,count,first+(count+row)%16);
        test(row,97-row,first);
        test(row,96-row,last-(96-row)*16);
        test(row,96-row,last-(96-row)*16+1);
    }
    test(0,0,last);test(0,1,Memory::base-1);test(0,1,~0u);test(96,0,first);
    test(0,~0u,first);test(~0u,1,first);test(20,3,first,false);
    checkDisplayTicks(app);
    std::printf("Checked %u ARM64 uniform copies, invalid ranges, guards and register state\n",cases);
}
}
