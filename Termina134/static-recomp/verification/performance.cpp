// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <chrono>
#include "../port/performance.hpp"
#include <cassert>
#include <thread>

int main(){
    using namespace saria::port;
    PeakMicros peak;
    assert(peak.take()==0);
    peak.add(30);peak.add(27);peak.add(89);
    assert(peak.take()==89 && peak.take()==0);
    peak.add(UINT64_MAX);
    assert(peak.take()==UINT32_MAX);
    std::thread producer([&]{for(unsigned i=0;i<50000;i++)peak.add(i);});
    unsigned maxSeen=0;
    for(unsigned i=0;i<5000;i++)maxSeen=std::max(maxSeen,peak.take());
    producer.join();
    assert(std::max(maxSeen,peak.take())==49999);
    ThreadBudget frames;
    frames.sample();
    assert(!frames.gap.take() && !frames.cpu.take());
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    frames.sample();
    assert(frames.gap.take()>=9000);
    frames.reset();
    frames.sample();
    assert(!frames.gap.take());
}
