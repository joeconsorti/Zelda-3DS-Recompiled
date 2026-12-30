// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
namespace saria::port {
// Android events are delivered and consumed on the game thread. Keep
// bounded histories in newest-first read order, without callback allocation.
struct Motion {
    using Quaternion=std::array<float,4>;
    using Vector=std::array<float,3>;
    using Sample=std::array<float,15>;
    using Acceleration=std::array<int16_t,3>;
    static_assert(sizeof(Sample)==60 && sizeof(Acceleration)==6);
    std::array<Sample,32> samples{};
    std::array<Acceleration,8> accelerations{};
    Quaternion zero{},current{};
    Vector angle{};
    int64_t timestamp{};
    uint64_t accelerationSerial{};
    unsigned head{},pending{},available{};
    bool ready{};

    void recenter(){
        ready=false;
        timestamp=head=pending=0;
        angle={};
    }
    void reset(){
        recenter();
        available=0;
        // Move into a new generation so readers from before a pause do
        // not confuse new samples with the last index they consumed.
        accelerationSerial+=8;
    }
    static Quaternion inverse(Quaternion q){return {-q[0],-q[1],-q[2],q[3]};}
    static Quaternion product(Quaternion a,Quaternion b){
        auto [x,y,z,w]=a;
        auto [i,j,k,r]=b;
        return {w*i+x*r+y*k-z*j,w*j+y*r+z*i-x*k,w*k+z*r+x*j-y*i,w*r-x*i-y*j-z*k};
    }
    bool rotate(float x,float y,float z,float w,int64_t ns=0){
        const float magnitude=std::sqrt(x*x+y*y+z*z+w*w);
        if(!(magnitude>.5f && magnitude<1.5f) || ns<0 || (ns && ns<=timestamp))return false;
        Quaternion next{x/magnitude,y/magnitude,z/magnitude,w/magnitude};
        if(!ready)zero=next;
        Sample sample{};
        // Use the shortest arc. Android may report q and -q for the same
        // orientation. Never integrate across a gap in the sensor stream.
        if(timestamp && ns>timestamp && ns-timestamp<=250000000){
            auto delta=product(inverse(current),next);
            if(delta[3]<0)for(auto& v:delta)v=-v;
            const float length=std::hypot(delta[0],delta[1],delta[2]);
            const float scale=length>1e-7f?2*std::atan2(length,delta[3])/length:2.f;
            const float dt=float(ns-timestamp)*1e-9f;
            for(unsigned i=0;i<3;++i){
                const float change=delta[i]*scale;
                sample[i]=change/dt;
                angle[i]+=change;
            }
        }
        timestamp=ns;
        current=next;
        ready=true;
        std::copy(angle.begin(),angle.end(),sample.begin()+3);
        auto [a,b,c,d]=product(inverse(zero),current);
        const float matrix[]={1-2*(b*b+c*c),2*(a*b-c*d),2*(a*c+b*d),
                              2*(a*b+c*d),1-2*(a*a+c*c),2*(b*c-a*d),
                              2*(a*c-b*d),2*(b*c+a*d),1-2*(a*a+b*b)};
        std::copy_n(matrix,9,sample.begin()+6);
        head=(head+1)%samples.size();
        samples[head]=sample;
        pending=std::min(pending+1,unsigned(samples.size()));
        return true;
    }
    // Gyroscope fallback for phones without a fused rotation vector.
    bool gyroscope(float x,float y,float z,int64_t ns){
        const float speed=std::hypot(x,y,z);
        if(ns<=timestamp || !std::isfinite(speed))return false;
        if(!ready)return rotate(0,0,0,1,ns);
        const float dt=timestamp && ns-timestamp<=250000000?float(ns-timestamp)*1e-9f:0.f;
        const float half=speed*dt*.5f;
        const float scale=speed?std::sin(half)/speed:0;
        auto q=product(current,{x*scale,y*scale,z*scale,std::cos(half)});
        return rotate(q[0],q[1],q[2],q[3],ns);
    }
    void accelerate(float x,float y,float z){
        if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z))return;
        const auto quantize=[](float a){
            return int16_t(std::lround(std::clamp(a*(512.f/9.80665f),-32768.f,32767.f)));
        };
        ++accelerationSerial;
        accelerations[accelerationSerial%8]={quantize(x),quantize(y),quantize(z)};
        available=std::min(available+1,7u);
    }
    unsigned accelerationCount(uint64_t generation,unsigned index,unsigned capacity)const{
        if(!capacity || capacity>0x7fffffff)return 0;
        unsigned count=std::min(available,capacity);
        if(index<8 && generation<=accelerationSerial/8){
            const uint64_t previous=generation*8+index;
            if(previous<=accelerationSerial && accelerationSerial-previous<count)
                count=unsigned(accelerationSerial-previous);
        }
        return count;
    }
    bool orientation(unsigned char* result)const{
        if(!ready || !result)return false;
        std::memcpy(result,samples[head].data(),sizeof(Sample));
        return true;
    }
    void read(unsigned char* out,unsigned count){
        for(unsigned i=0;i<count;++i){
            const auto& sample=samples[(head+samples.size()-i)%samples.size()];
            std::memcpy(out+i*sizeof(Sample),sample.data(),sizeof(Sample));
        }
        if(count)pending=0;
    }
};
}
