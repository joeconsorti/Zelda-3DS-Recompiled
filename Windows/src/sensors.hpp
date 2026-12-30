// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <atomic>
#include <thread>
#include <mutex>
namespace desktop {
class Sensors {
    struct Reading {
        float rate[3]{},gravity[3]{};
        long long ns=0;
    };
    std::array<Reading,32> queue{};
    std::atomic<bool> stop{false},enabled{false};
    unsigned count=0;
    std::mutex lock;
    std::thread worker;
    void run();
public:
    void start(){if(!worker.joinable())worker=std::thread([this]{run();});}
    void pause(){
        enabled.store(false,std::memory_order_relaxed);
        std::lock_guard guard(lock);
        count=0;
    }
    ~Sensors(){stop=true;if(worker.joinable())worker.join();}
    template<class Platform> void process(Platform& app,bool active,bool direct){
        if(!worker.joinable())return;
        if(!active){if(enabled)pause();return;}
        enabled.store(true,std::memory_order_relaxed);
        std::unique_lock guard(lock,std::try_to_lock);
        if(!guard)return;
        for(unsigned i=0;i<count;i++){
            auto& s=queue[i];
            auto g=s.gravity,v=s.rate;
            if(g[0]||g[1]||g[2]){
                app.gyro.gravity(g[0],g[1],g[2]);
                app.motion.accelerate(g[0],g[1],g[2]);
            }
            if(direct){
                app.gyro.rate(v[0],v[1],v[2],s.ns);
                app.motion.rotate(0,0,0,1,s.ns);
            }else app.motion.gyroscope(v[0],v[1],v[2],s.ns);
        }
        count=0;
    }
};
}
