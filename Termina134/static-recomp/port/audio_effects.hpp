// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace saria::port {
// The input buses use signed PCM. Intermediate values may exceed the final
// output range when multiple sources play, so clamp only at the bus limit.
inline int32_t sendSample(float v){
    return int32_t(std::clamp(v*32768.f,-16777216.f,16777216.f));
}
inline int32_t feedbackSample(int32_t x,int32_t gain){
    // 0x4a0284 and 0x4a03cc multiply the magnitude, shift the product
    // arithmetically, then restore the sign. Keep the low 32 product bits.
    const auto magnitude=x<0?0u-uint32_t(x):uint32_t(x);
    const auto value=int32_t(magnitude*gain)>>7;
    return x<0?-value:value;
}

// US 0x4a020c. The return is the old ring value. Filter the input minus
// feedback before writing it into the ring, separately for each channel.
class DelayEffect {
    std::vector<int32_t> ring=std::vector<int32_t>(2*48000);
    int32_t filtered[2]{},feedback{},smooth{},input{};
    unsigned cursor{},filled{};
public:
    unsigned frames{};
    void set(unsigned length,float gain,float damping,float feed){
        if(length!=frames){
            cursor=filled=0;
            filtered[0]=filtered[1]=0;
        }
        frames=length;
        feedback=int32_t(gain*128.f);
        smooth=int32_t(damping*128.f);
        input=int32_t(feed*128.f);
    }
    std::array<int32_t,2> sample(std::array<int32_t,2> sends){
        std::array<int32_t,2> out{};
        if(!frames)return out;
        for(unsigned ch=0;ch<2;++ch){
            auto& slot=ring[2*cursor+ch];
            out[ch]=filled==frames?slot:0;
            const auto next=uint32_t(sends[ch])-feedbackSample(out[ch],feedback);
            filtered[ch]=int32_t(next*input+uint32_t(filtered[ch])*smooth)>>7;
            slot=filtered[ch];
        }
        if(filled<frames)++filled;
        if(++cursor==frames)cursor=0;
        return out;
    }
};

struct ReverbSettings {
    uint32_t preDelayMs{},decayMs{},size{};
    float diffusion{},damping{},earlyGain{},lateGain{};
    std::array<uint32_t,3> lines{3040,3680,2080};
};

// US Rev 1 0x497aa0. The effect works in signed samples with integer Q7
// coefficients. Compute coefficients at the authored clock, then convert
// delay times once for the output clock. No power functions on the callback.
struct RoomMix {
    enum Path {Early,Lead,CombA,CombB,AllPass,Paths};
    std::array<uint32_t,Paths> length{};
    int32_t combA{},combB{},diffusion{},damping{},early{},late{};
    bool prepare(const ReverbSettings& s,uint32_t rate){
        *this={};
        if(s.preDelayMs>1000 || s.decayMs>60000 || s.size>1000)return false;
        for(float v:{s.diffusion,s.damping,s.earlyGain,s.lateGain})
            if(!(v>=0 && v<=1))return false;
        if(!s.decayMs || (!s.earlyGain && !s.lateGain))return true;
        auto blocks=[](uint32_t ms){return 160u*std::max(1u,uint32_t(ms*.20458264648914337f));};
        length={blocks(s.preDelayMs),blocks(s.size),s.lines[0],s.lines[1],s.lines[2]};
        for(unsigned i=0;i<Paths;++i){
            auto& n=length[i];
            // A zero rate keeps the original clock for offline comparisons.
            if(rate)n=uint32_t((uint64_t(n)*4888*rate+80000000)/160000000);
            if(!n || n>capacity(i))return false;
        }
        auto q7=[](float v){return int32_t(v*128.f);};
        auto feedback=[&](uint32_t n){
            const float samples=s.decayMs*.001f*32728.f;
            return q7(std::pow(10.f,(-3.f*n)/samples));
        };
        combA=feedback(s.lines[0]);combB=feedback(s.lines[1]);
        diffusion=q7(s.diffusion);damping=q7(std::min(s.damping,.95f));
        early=q7(s.earlyGain);late=q7(s.lateGain);
        return true;
    }
    static constexpr uint32_t capacity(unsigned i){return i<=Lead?48000:8192;}
};

// 0x4a0318 processes two independent channels in blocks of 160 samples.
// Retain cursors across arbitrary AAudio callback sizes. The early return
// and late input delay run in parallel, followed by two combs in difference,
// an all-pass stage and a one-pole filter.
class RoomEffect {
    using Stereo=std::array<int32_t,2>;
    struct Line {
        std::vector<Stereo> data;
        uint32_t cursor{};
    };
    std::array<Line,RoomMix::Paths> lines;
    RoomMix mix{};
    Stereo previous{};
    uint32_t filled{};
public:
    RoomEffect(){
        for(unsigned i=0;i<lines.size();++i)lines[i].data.resize(RoomMix::capacity(i));
    }
    bool active()const{return mix.length[0]!=0;}
    void set(const RoomMix& next){
        if(mix.length!=next.length){
            for(auto& line:lines)line.cursor=0;
            filled=0;
            previous={};
        }
        mix=next;
    }
    Stereo sample(Stereo input){
        using P=RoomMix;
        Stereo result{};
        if(!active())return result;
        for(unsigned ch=0;ch<2;++ch){
            auto tap=[&](unsigned i)->int32_t&{return lines[i].data[lines[i].cursor][ch];};
            auto read=[&](unsigned i){return filled>=mix.length[i]?tap(i):0;};
            const int32_t early=read(P::Early),lead=read(P::Lead);
            tap(P::Early)=tap(P::Lead)=input[ch];
            const int32_t a=read(P::CombA),b=read(P::CombB),all=read(P::AllPass);
            tap(P::CombA)=int32_t(uint32_t(lead)+feedbackSample(a,mix.combA));
            tap(P::CombB)=int32_t(uint32_t(lead)+feedbackSample(b,mix.combB));
            const int32_t diff=int32_t(uint32_t(a)-b+feedbackSample(all,mix.diffusion));
            tap(P::AllPass)=diff;
            const int32_t late=int32_t(uint32_t(all)-feedbackSample(diff,mix.diffusion));
            const int32_t damp=int32_t((uint32_t(previous[ch])+late)*mix.damping)>>7;
            previous[ch]=int32_t(uint32_t(late)-damp);
            result[ch]=int32_t(uint32_t(early)*mix.early+uint32_t(previous[ch])*mix.late)>>7;
        }
        for(unsigned i=0;i<lines.size();++i)
            if(++lines[i].cursor==mix.length[i])lines[i].cursor=0;
        if(filled<48000)++filled;
        return result;
    }
};
}
