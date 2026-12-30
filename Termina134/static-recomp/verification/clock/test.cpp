// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../port/android/display_clock.hpp"
#include <future>
#include <cstdio>
using Clock=saria::port::DisplayClock;
int main(){
    using namespace std::chrono_literals;
    for(int session=0;session<10;session++){
        Clock clock;
        clock.enable(false);
        clock.start();
        int64_t stamp=0,interval=0;
        for(int i=0;i<10;i++){
            assert(clock.panel(stamp,interval)==Clock::Paused);
            assert(clock.wait()==Clock::Paused);
            auto blocked=std::async(std::launch::async,[&]{clock.awaitResume();});
            assert(blocked.wait_for(1ms)==std::future_status::timeout);
            clock.enable(true);
            blocked.get();
            assert(clock.wait()==Clock::Pulse);
            auto before=stamp;
            assert(clock.panel(stamp,interval)==Clock::Pulse);
            assert(stamp>before && interval>0);
            clock.enable(false);
        }
        auto pending=std::async(std::launch::async,[&]{clock.awaitResume();});
        assert(pending.wait_for(1ms)==std::future_status::timeout);
        clock.stop();
        pending.get();
        assert(clock.wait()==Clock::Stopped);
        assert(clock.panel(stamp,interval)==Clock::Stopped);
    }
    puts("PASS 10 display clock lifetimes, 100 pause/resume cycles, stop during suspended presentation");
}
