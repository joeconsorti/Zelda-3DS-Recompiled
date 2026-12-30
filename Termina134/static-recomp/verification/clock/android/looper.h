// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <mutex>
#include <condition_variable>
#include <chrono>
struct ALooper{
    std::mutex mutex;
    std::condition_variable signal;
    bool wake{};
    void (*callback)(long,void*){};
    void* data{};
};
static thread_local ALooper loop;
enum {ALOOPER_PREPARE_ALLOW_NON_CALLBACKS=1,ALOOPER_POLL_ERROR=-4};
inline ALooper* ALooper_prepare(int){return &loop;}
inline void ALooper_wake(ALooper* p){
    std::lock_guard lock(p->mutex);
    p->wake=true;
    p->signal.notify_one();
}
inline int ALooper_pollOnce(int,void*,void*,void*){
    using namespace std::chrono;
    std::unique_lock lock(loop.mutex);
    auto wake=[](){return loop.wake;};
    if(loop.callback)loop.signal.wait_for(lock,milliseconds(3),wake);
    else loop.signal.wait(lock,wake);
    if(loop.wake){loop.wake=false;return -1;}
    auto fn=loop.callback;
    loop.callback=nullptr;
    lock.unlock();
    fn(duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count(),loop.data);
    return -2;
}
