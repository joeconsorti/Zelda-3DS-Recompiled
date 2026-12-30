// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "platform.hpp"
namespace saria::port {
inline bool Platform::paceDisplay(U request){
        if(request<0x400 || request>0x402)return false;
        if(waitDisplay){
            if(!waitDisplay(*this))return false;
        }else{
            const auto now=Clock::now();
            constexpr auto interval=std::chrono::nanoseconds(16666667);
            if(now>nextDisplay+interval)nextDisplay=now;
            if(now<nextDisplay)events.delay(
                std::chrono::duration_cast<std::chrono::nanoseconds>(nextDisplay-now).count());
            if(cancelled)return false;
            if(Clock::now()>nextDisplay+interval)nextDisplay=Clock::now();
            nextDisplay+=interval;
        }
        ++displayTicks;
        return true;
}
// Shared host SDK handlers. Each title supplies the address of its input object.
inline bool Platform::deviceRequest(Context& c,U inputOwner,U gyroOffset){
    auto* r=c.r;
    switch(c.svc){
    case OpenInput:{
        if(inputReady || r[0]!=inputOwner)return false;
        // The instrument's motion reader also waits directly on this
        // readiness event. A stationary sample is available from startup,
        // even on phones without a gyroscope.
        U ready{};
        if(events.create(1,ready) || events.set(ready,true) || !ram.put(inputOwner+gyroOffset,ready))return false;
        inputReady=true;break;
    }
    case EnableAcceleration:
        if(!inputReady)return false;
        ++accelerationEnabled;break;
    case DisableAcceleration:
        // The Ocarina temporarily shares the motion reader with gameplay.
        if(!inputReady)return false;
        if(accelerationEnabled)--accelerationEnabled;
        break;
    case ReadAcceleration:{
        if(!accelerationEnabled || !ram.at(r[13],8) || !ram.at(r[3],4))return false;
        const U stamp=ram.get(r[13]),cursor=ram.get(r[13]+4);
        if(!ram.at(stamp,8) || !ram.at(cursor,4))return false;
        const Wide generation=ram.get(stamp)|(Wide(ram.get(stamp+4))<<32);
        U count=motion.accelerationCount(generation,ram.get(cursor),r[2]);
        if(count){
            auto* dst=ram.at(r[1],6*count);
            if(!dst)return false;
            const auto serial=motion.accelerationSerial;
            for(U i=0;i<count;++i)
                std::memcpy(dst+6*i,motion.accelerations[(serial-i)%8].data(),6);
            ram.put(stamp,U(serial/8));ram.put(stamp+4,U(serial>>35));
            ram.put(cursor,U(serial%8));
        }
        ram.put(r[3],count);
        break;
    }
    case EnableMotion:
        if(!inputReady)return false;
        motionEnabled=true;break;
    case ReadMotionHistory:{
        if(!motionEnabled || !ram.at(r[2],4))return false;
        U count=r[3]>0x7fffffff?0:std::min(motion.pending,r[3]);
        if(count){
            auto* out=ram.at(r[1],count*sizeof(Motion::Sample));
            if(!out)return false;
            motion.read(out,count);
        }
        ram.put(r[2],count);
        break;
    }
    case ResetOrientation:
        if(!motionEnabled)return false;
        motion.recenter();break;
    case ReadOrientation:
        if(!motionEnabled || !ram.at(r[1],60))return false;
        r[0]=motion.orientation(ram.at(r[1],60));
        return true;
    case BeginSettings: ++settingsReaders;break;
    case EndSettings:
        if(!settingsReaders)return false;
        --settingsReaders;break;
    case Region:
        if(!settingsReaders || !ram.at(r[0],1))return false;
        *ram.at(r[0],1)=1; // US release
        break;
    case ReadSettings:{
        auto* dest=ram.at(r[0],r[1]);
        if(!settingsReaders || !dest)return false;
        if(r[1]==1 && r[2]==0xa0002)*dest=language;
        else if(r[1]==1 && r[2]==0x70001)*dest=1; // stereo
        else if(r[1]==32 && r[2]==0x50005){
            // Projection divides by the physical camera distance even in mono.
            constexpr float geometry[]={62,289,76.8f,46.08f,10,5,55.58f,21.57f};
            std::memcpy(dest,geometry,sizeof(geometry));
        }
        else return false;
        break;
    }
    case AppStart:
        if(started)return false;
        started=true;
        break;
    case Activate:
        if(!started || cancelled)return false;
        active=true;
        break;
    case Sleep:{
        const auto ns=std::bit_cast<int64_t>(r[0]|(Wide(r[1])<<32));
        ++sleeps;
        if(ns<=0)std::this_thread::yield();
        else {
            sleepNanos+=ns;
            events.delay(ns);
        }
        break;
    }
    case Priority:
        // Android schedules the low latency callback on its own audio thread.
        if(r[0]>1 || !audio.open())return false;
        break;
    case RegisterDisplay:{
        if(r[1]>=std::size(displayCallbacks)){r[0]=0;return true;}
        const U previous=displayCallbacks[r[1]];
        displayCallbacks[r[1]]=r[0];
        r[0]=previous;
        return true;
    }
    case PublishBuffer:
        // These are process-private staging bytes, consumed on the same thread.
        if(!ram.at(r[0],r[1]))return false;
        break;
    case FileOpen: case FileLength: case FileRead: case FileClose:
        return fileRequest(c);
    case OpenDisplay:
#ifdef SARIA_VERIFY_VIEWS
        // Only the host reference queue reads its original software limit.
        if(!ram.put(0x558a98+12,0x10000000))return false;
#endif
        display=Display::Owned;
        nextDisplay=Clock::now();
        break;
    case SetSurface:{
        if(r[0]>=2 || !ram.at(r[13],12))return false;
        U stride=ram.get(r[13]);
        if(stride<240 || stride>4096 || !ram.at(r[2],Wide(stride)*(r[0]?320:400)))return false;

        break;
    }
    default:return false;
    }
    r[0]=0;
    return true;
}
}
