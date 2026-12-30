// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../platform.hpp"
#include "../spatial.hpp"
#include <cassert>

namespace saria::port {
// Isolated host run. Supply planar signed samples to the compiled US player
// and compare both channels, including late returns and ring wraparound.
inline void checkRoom(Platform& app){
    auto& ram=app.ram;
    constexpr U obj=0xa00000,ptrs=obj+512,first=obj+1024,history=0xb00000;
    constexpr U offsets[]={0x38,0x48,0x58,0x5c,0x78};
    for(auto settings:{ReverbSettings{60,4000,100,.5f,.4f,.6f,.4f},
                       ReverbSettings{10,1800,30,.78f,.51f,.8f,.15f,{480,960,640}},
                       ReverbSettings{0,200,0,.2f,.98f,.1f,.9f}}){
        RoomMix mix;
        assert(mix.prepare(settings,0));
        RoomEffect native;
        native.set(mix);
        std::memset(ram.at(obj,512),0,512);
        ram.put(obj+4,settings.preDelayMs);ram.put(obj+8,settings.decayMs);
        ram.put(obj+12,settings.size);
        ram.put(obj+16,std::bit_cast<U>(settings.diffusion));
        ram.put(obj+20,std::bit_cast<U>(settings.damping));
        ram.put(obj+28,std::bit_cast<U>(settings.earlyGain));
        ram.put(obj+32,std::bit_cast<U>(settings.lateGain));
        for(U i=0;i<3;++i)ram.put(obj+0x2c+4*i,settings.lines[i]);
        U cursor=history;
        for(U ch=0;ch<2;++ch){
            ram.put(ptrs+4*ch,first+ch*640);
            for(U k=0;k<5;++k){
                ram.put(obj+offsets[k]+ch*(k==2 || k==3?8:4),cursor);
                cursor+=mix.length[k]*4;
            }
        }
        ram.put(obj+0x24,history);ram.put(obj+0x28,cursor-history);
        U result{};
        auto caller=app.main;
        assert(app.callback(caller,0x497aa0,obj,result));
        constexpr U lengths[]={0x98,0xa0,0xa8,0xac,0xc0};
        for(U k=0;k<5;++k)assert(ram.get(obj+lengths[k])==mix.length[k]);
        assert(ram.get(obj+0xb8)==U(mix.combA) && ram.get(obj+0xbc)==U(mix.combB));
        assert(ram.get(obj+0xc8)==U(mix.diffusion) && ram.get(obj+0xe8)==U(mix.damping));
        assert(ram.get(obj+0xdc)==U(mix.early) && ram.get(obj+0xe0)==U(mix.late));
        ram.put(obj+0x100,1);
        U rng=193;
        for(U block=0;block<130;++block){
            std::array<int32_t,2> expected[160];
            for(U i=0;i<160;++i){
                std::array<int32_t,2> input{};
                for(U ch=0;ch<2;++ch){
                    rng=rng*1664525u+1013904223u;
                    if(block<60)input[ch]=int32_t(rng>>17)-16384;
                    ram.put(first+ch*640+i*4,U(input[ch]));
                }
                expected[i]=native.sample(input);
            }
            caller.r[1]=ptrs;
            assert(app.callback(caller,0x4a0318,obj,result));
            for(U i=0;i<160;++i)for(U ch=0;ch<2;++ch)
                assert(ram.get(first+ch*640+4*i)==U(expected[i][ch]));
        }
    }
    std::puts("Room coefficients and 124800 channel samples matched the compiled effect");
}

inline void checkDelay(Platform& app){
    auto& ram=app.ram;
    constexpr U obj=0xa00000,ptrs=obj+512,first=obj+1024,history=0xb00000;
    // Include the actual Inside the Deku Tree preset in the source-clock comparison.
    struct Preset { U ms; float feedback,damping; };
    for(auto [ms,feedback,damping]:std::array<Preset,5>{{
        {1,.74f,.38f},{10,.74f,.38f},{95,.74f,.38f},{240,.74f,.38f},{256,.625f,.2f}}}){
        std::memset(ram.at(obj,512),0,512);
        constexpr U params=obj+128;
        ram.put(params,ms);
        ram.put(params+4,std::bit_cast<U>(feedback));
        ram.put(params+8,std::bit_cast<U>(damping));
        ram.put(params+12,0);
        U result{};
        auto caller=app.main;
        caller.r[1]=params;
        assert(app.callback(caller,0x2d3bd0,obj,result) && result==1);
        const U n=160*std::max(1u,ms*1000/4888);
        assert(ram.get(obj+0x3c)*160==n);
        DelayEffect effect;
        effect.set(n,feedback,damping,1-damping);
        std::memset(ram.at(history,n*8),0,n*8);
        ram.put(obj+0x1c,history);ram.put(obj+0x20,history+4*n);
        *ram.at(obj+0x56,1)=1;
        ram.put(ptrs,first);ram.put(ptrs+4,first+640);
        U rng=47;
        for(U block=0;block<120;++block){
            std::array<int32_t,2> expected[160];
            for(U i=0;i<160;++i){
                std::array<int32_t,2> input{};
                for(U ch=0;ch<2;++ch){
                    rng=rng*1664525u+1013904223u;
                    if(block<60)input[ch]=int32_t(rng>>17)-16384;
                    ram.put(first+ch*640+i*4,U(input[ch]));
                }
                expected[i]=effect.sample(input);
            }
            caller.r[1]=ptrs;
            assert(app.callback(caller,0x4a020c,obj,result));
            for(U i=0;i<160;++i)for(U ch=0;ch<2;++ch)
                assert(ram.get(first+ch*640+4*i)==U(expected[i][ch]));
        }
    }
    std::puts("Delay feedback and 192000 channel samples matched the compiled effect");
}
}

namespace saria::port {
inline void checkModulation(Platform& app){
    Wide bytes{};
    auto data=saria_asset(&app.assets,"@audio/modulation",&bytes);
    if(!data)return; // Older packs use the continuous oscillator.
    ModulationBank bank;
    assert(bank.open(data,bytes));
    constexpr U obj=0xa00000;
    auto call=[&](U pc,U arg,float input=0){
        auto c=app.main;
        c.r[0]=arg;c.r[1]=5;c.r[14]=0xfffffff0;c.fp[0]=std::bit_cast<U>(input);
        assert(app.run(c,pc,1000000)==bad_target && c.missing_target==0xfffffff0);
        return std::bit_cast<float>(c.fp[0]);
    };
    for(int units=-6144;units<=6144;++units)
        assert(call(0x486864,U(units))==bank.pitch(float(units)/256));
    for(int level=-1024;level<=128;++level){
        float amount=float(level)/64;
        assert(call(0x2cdd7c,0,amount*6)==bank.tremolo(amount));
    }
    for(float hz:{1.5625f,5.078125f,24.609375f,49.609375f}){
        constexpr float depth=95.f/128;
        ModulationClock state;
        auto& ram=app.ram;
        ram.put(obj,std::bit_cast<U>(depth));ram.put(obj+4,std::bit_cast<U>(hz));
        ram.put(obj+8,10);ram.put(obj+12,3);ram.put(obj+16,0);ram.put(obj+20,0);
        for(int step=0;step<514;++step){
            float expected=call(0x2cddd4,obj);
            for(int i=0;i<240;++i){
                float actual=step<2?0:state.next(bank,hz,depth,3);
                assert(expected==actual);
            }
            call(0x4879a0,obj);
            assert(state.phase==std::bit_cast<float>(ram.get(obj+20)));
        }
    }
    std::puts("Compiled modulation matched 12289 pitch steps, 1153 gain values and 2056 control intervals");
}
}

namespace saria::port {
inline void checkSpatial(Platform& app){
    constexpr U src=0xa00000,ear=src+128,control=src+256,out=src+512;
    auto& ram=app.ram;
    auto put=[&](U p,float f){ram.put(p,std::bit_cast<U>(f));};
    std::memset(ram.at(src,1024),0,1024);
    ram.put(control+0x1c,32);
    put(ear+0x4c,5);put(ear+0x50,5);
    constexpr float pi=3.14159265f;
    U count=0;
    for(float distance:{0.f,2.f,5.f,10.f,111.f})
        for(float y:{-5.f,0.f,10.f})
            for(int deg=-180;deg<=180;deg+=5){
                const float x=distance*std::sin(deg*pi/180),z=-distance*std::cos(deg*pi/180);
                put(src,x);put(src+4,y);put(src+8,z);
                auto c=app.main;
                c.r[0]=src;c.r[1]=out;c.r[2]=out+4;c.r[14]=0xfffffff0;
                const float args[]={5,std::sqrt(x*x+y*y+z*z),.9f,pi/6,pi*2/3,0};
                std::memcpy(c.fp,args,sizeof(args));
                assert(app.run(c,0x40335c,100000)==bad_target && c.missing_target==0xfffffff0);
                const float expected=std::bit_cast<float>(ram.get(out));
                assert(std::abs(stereoPan(x,y,z,5)-expected)<2e-6f);
                for(U curve:{1,2}){
                    constexpr float decay=.875f;
                    put(src+0x24,decay);ram.put(src+0x28,curve);
                    auto v=app.main;
                    v.r[0]=control;v.r[1]=ear;v.r[2]=src;v.r[3]=out;v.r[14]=0xfffffff0;
                    v.r[13]-=8;ram.put(v.r[13],out+4);
                    assert(app.run(v,0x4036c0,100000)==bad_target && v.missing_target==0xfffffff0);
                    float gain=distanceGain(x,y,z,5,5,decay,curve);
                    assert(std::abs(gain-std::bit_cast<float>(ram.get(out)))<2e-6f);
                    assert(ram.get(out+4)==0u-U(32*(1-gain)));
                }
                ++count;
            }
    std::printf("Compiled stereo pan, both distance curves and priority matched at %u positions\n",count);
}
}
