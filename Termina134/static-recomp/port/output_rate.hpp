// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace saria::port {
// Cue time, envelopes and buses always use the same 48 kHz clock. AAudio
// normally accepts that clock directly. A route with another hardware clock
// needs conversion only once, at the boundary after the complete mix.
class OutputRate {
    static constexpr unsigned source=48000,taps=24,phases=256;
    using Stereo=std::array<float,2>;
    std::array<Stereo,taps> history{};
    std::array<std::array<float,taps>,phases> weights{};
    unsigned rate=source,phase{},due=1,head{};
public:
    // Game thread, before requestStart. No coefficient construction, memory
    // allocation or route queries on the real-time callback.
    bool prepare(unsigned hz){
        if(hz<8000 || hz>192000)return false;
        rate=hz;phase=head=0;due=1;history={};
        if(hz==source)return true;
        constexpr double pi=3.141592653589793;
        const double cutoff=std::min(1.,double(hz)/source)*.94;
        for(unsigned p=0;p<phases;++p){
            double sum=0;
            for(unsigned j=0;j<taps;++j){
                const double x=double(j)-taps/2+double(p)/phases;
                const double window=.5+.5*std::cos(pi*x/(taps/2));
                const double weight=window*(x==0?cutoff:std::sin(pi*cutoff*x)/(pi*x));
                weights[p][j]=float(weight);
                sum+=weight;
            }
            for(float& weight:weights[p])weight=float(weight/sum);
        }
        return true;
    }
    template<class Mixer>
    void render(Mixer& mixer,float* out,int frames){
        static_assert(Mixer::rate==source);
        if(rate==source){mixer.render(out,frames);return;}
        // Use integer phase across callbacks. Consume exactly enough input
        // to reach the last output sample, including on a one-frame callback.
        constexpr unsigned block=64;
        float input[2*block*(source/8000)];
        while(frames>0){
            const unsigned n=std::min(unsigned(frames),block);
            const unsigned need=due+(phase+(n-1)*source)/rate;
            if(need)mixer.render(input,int(need));
            const auto* next=input;
            for(unsigned i=0;i<n;++i){
                for(unsigned left=due;left;--left){
                    head=head?head-1:taps-1;
                    history[head]={next[0],next[1]};
                    next+=2;
                }
                const auto& kernel=weights[phase*phases/rate];
                float l=0,r=0;
                for(unsigned j=0;j<taps;++j){
                    const auto& pair=history[(head+j)%taps];
                    l+=kernel[j]*pair[0];r+=kernel[j]*pair[1];
                }
                *out++=std::clamp(l,-1.f,1.f);
                *out++=std::clamp(r,-1.f,1.f);
                phase+=source;
                due=phase/rate;
                phase%=rate;
            }
            frames-=n;
        }
    }
};
}
