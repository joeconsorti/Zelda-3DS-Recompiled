// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <android/choreographer.h>
#include <android/looper.h>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

namespace saria::port {
// Own the frame callback on its own Android looper. Window replacement and
// Vulkan submission are allowed to block without holding the clock lock.
class DisplayClock {
    std::thread worker;
    std::mutex mutex;
    std::condition_variable changed;
    ALooper* looper{};
    bool stopped{},enabled=true,unavailable{};
    bool queued{}; // looper thread only
    int64_t stamp{},deadline{},latest{},refresh=16666667;
    static constexpr int64_t period=16666667;
    static void frame(long when,void* data){
        // The target is exclusively arm64-v8a, including on API 28.
        static_assert(sizeof(long)==8);
        auto& self=*static_cast<DisplayClock*>(data);
        self.queued=false;
        std::lock_guard lock(self.mutex);
        if(self.enabled && when>self.latest){
            const auto delta=when-self.latest;
            if(self.latest && delta>=2000000 && delta<=25000000)
                self.refresh=(self.refresh*3+delta)/4;
            self.latest=self.stamp=when;
            self.changed.notify_all();
        }
    }
    void run(){
        auto* loop=ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
        auto* clock=loop?AChoreographer_getInstance():nullptr;
        {
            std::lock_guard lock(mutex);
            if(!clock){unavailable=true;changed.notify_all();return;}
            looper=loop;
        }
        for(;;){
            bool request;
            {
                std::lock_guard lock(mutex);
                if(stopped)break;
                request=enabled && !queued;
            }
            if(request){
                queued=true;
                AChoreographer_postFrameCallback(clock,frame,this);
            }
            if(ALooper_pollOnce(-1,nullptr,nullptr,nullptr)==ALOOPER_POLL_ERROR)break;
        }
        std::lock_guard lock(mutex);
        looper=nullptr;
        unavailable=true;
        changed.notify_all();
    }
public:
    void start(){worker=std::thread(&DisplayClock::run,this);}
    void enable(bool active){
        std::lock_guard lock(mutex);
        if(enabled==active)return;
        enabled=active;
        stamp=deadline=latest=0;
        if(looper)ALooper_wake(looper);
        changed.notify_all();
    }
    void stop(){
        {
            std::lock_guard lock(mutex);
            stopped=true;
            if(looper)ALooper_wake(looper);
            changed.notify_all();
        }
        if(worker.joinable())worker.join();
    }
    ~DisplayClock(){stop();}
    enum Result {Pulse,Paused,Stopped,Unavailable};
    // Independent reader of every physical panel pulse. The game's
    // 60 Hz display service consumes only stamp, never latest.
    Result panel(int64_t& seen,int64_t& interval){
        std::unique_lock lock(mutex);
        auto ready=[&]{return stopped || !enabled || (latest>seen);};
        if(!changed.wait_for(lock,std::chrono::milliseconds(26),ready)){
            // Lost callback or no Choreographer. Do not spin or hold the
            // game thread hostage while waiting for the display to return.
            seen=std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            interval=period;
            return Unavailable;
        }
        if(stopped)return Stopped;
        if(!enabled)return Paused;
        seen=latest;
        interval=refresh;
        return Pulse;
    }
    void awaitResume(){
        std::unique_lock lock(mutex);
        changed.wait(lock,[&]{return stopped || enabled;});
    }
    Result wait(){
        std::unique_lock lock(mutex);
        // Keep game display notifications at 60 Hz across 60/90/120 Hz
        // panels. Retain fractional phase and never replay a missed burst.
        auto ready=[&]{
            return stopped || !enabled || unavailable || (stamp && stamp+300000>=deadline);
        };
        if(!changed.wait_for(lock,std::chrono::milliseconds(100),ready))return Unavailable;
        if(stopped)return Stopped;
        if(!enabled)return Paused;
        if(unavailable)return Unavailable;
        if(!deadline || stamp>=deadline+period)deadline=stamp;
        deadline+=period;
        stamp=0;
        return Pulse;
    }
};
}
