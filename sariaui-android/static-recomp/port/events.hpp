// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "memory.hpp"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <array>
#include <algorithm>
#include <vector>

namespace saria::port {
// Process-local objects only. The game sees opaque 32-bit IDs, never an
// Android descriptor or a pointer into the native synchronization objects.
class Events {
    using Clock=std::chrono::steady_clock;
    using Lock=std::unique_lock<std::mutex>;
    struct Event { U id{},mode{}; bool signalled{}; Wide generation{}; };
    struct Waiter { U address; bool notified{}; };
    std::array<Event,256> events{};
    std::vector<Waiter*> waiting;
    std::mutex mutex;
    std::condition_variable changed;
    U next=0x02000000;
    bool stopped{},interrupted{};
    void* lifecycle{};
    bool (*resume)(void*){};
    Event* find(U id){
        auto& e=events[id&255];
        return id && e.id==id?&e:nullptr;
    }
    template<class Ready>
    U sleep(Lock& lock,int64_t ns,Ready ready){
        // An Android pause can arrive while this thread is waiting on
        // an event, address, lock or delay. Leave the waiter registered
        // and pump the activity without holding the synchronization lock.
        using Nanos=std::chrono::nanoseconds;
        for(;;){
            if(stopped)return cancelled;
            if(interrupted && resume){
                interrupted=false;
                lock.unlock();
                const bool running=resume(lifecycle);
                lock.lock();
                if(!running)return cancelled;
                continue;
            }
            if(ready())return 0;
            if(!ns)return timeout;
            if(ns<0){
                changed.wait(lock);
            }else{
                const auto now=Clock::now();
                const auto left=std::chrono::duration_cast<Nanos>(Clock::time_point::max()-now);
                changed.wait_until(lock,now+std::min(left,Nanos(ns)));
                const auto elapsed=std::chrono::duration_cast<Nanos>(Clock::now()-now);
                ns-=std::clamp<int64_t>(elapsed.count(),0,ns);
            }
        }
    }
    void notify(U address,int32_t count){
        if(!count)return;
        for(auto* w:waiting)if(!w->notified && w->address==address){
            w->notified=true;
            if(count>0 && !--count)break;
        }
        changed.notify_all();
    }
public:
    // Result values are read by existing error branches in the US image.
    static constexpr U invalid=0xd8e007f7,range=0xd8e007fd,timeout=0x09401bfe;
    static constexpr U cancelled=0xe0a01bf5,arbiter=0x01000001;
    // Install on the game thread before entering compiled code. The UI
    // thread can request a pause but never calls game-owned services.
    void onInterrupt(void* object,bool (*handler)(void*)){
        Lock lock(mutex);
        lifecycle=object;
        resume=handler;
    }
    void interrupt(){
        Lock lock(mutex);
        interrupted=true;
        changed.notify_all();
    }
    void stop(){
        Lock lock(mutex);
        stopped=true;
        changed.notify_all();
    }
    void delay(int64_t ns){
        Lock lock(mutex);
        sleep(lock,ns,[]{return false;});
    }
private:
    // Keep the owner and count in the shared header, since some callers
    // still inline the uncontended operation around a native slow path.
    bool claim(Lock& lock,Memory& memory,U address,U tls){
        for(;;){
            if(stopped)return false;
            const U state=memory.get(address);
            if(std::bit_cast<int32_t>(state)>0){
                memory.put(address,0u-state);
                memory.put(address+4,tls);
                return true;
            }
            if(!state || state==0x80000000u || memory.get(address+4)==tls)return false;
            memory.put(address,state-1);
            Waiter w{address};
            waiting.push_back(&w);
            U result=sleep(lock,-1,[&]{return w.notified;});
            waiting.erase(std::find(waiting.begin(),waiting.end(),&w));
            if(result)return false;
        }
    }
public:
    bool acquire(Memory& memory,U address,U tls){
        if(!tls || address%4 || !memory.at(address,8))return false;
        Lock lock(mutex);
        return claim(lock,memory,address,tls);
    }
    bool enter(Memory& memory,U address,U tls,U& depth){
        if(!tls || address%4 || !memory.at(address,12))return false;
        Lock lock(mutex);
        if(stopped)return false;
        if(memory.get(address+4)!=tls && !claim(lock,memory,address,tls))return false;
        depth=memory.get(address+8)+1;
        return depth && memory.put(address+8,depth);
    }
    bool leave(Memory& memory,U address,U tls,U& previous){
        if(!tls || address%4 || !memory.at(address,12))return false;
        Lock lock(mutex);
        previous=memory.get(address+8);
        const U state=memory.get(address);
        if(!previous || memory.get(address+4)!=tls || std::bit_cast<int32_t>(state)>=0)return false;
        memory.put(address+8,previous-1);
        if(previous==1){
            memory.put(address+4,0);
            memory.put(address,0u-state);
            if(state!=~0u)notify(address,1);
        }
        return true;
    }
private:
    // Thread handles are waitable until session exit. Their lifetime
    // belongs to the runner and cannot be signalled by game code.
    static constexpr U thread=3;
    U allocate(U mode,U& id){
        for(size_t i=0;i<events.size();++i){
            U handle=next++;
            if(next>=0x40000000)next=0x02000000;
            auto& e=events[handle&255];
            if(e.id)continue;
            e={handle,mode};
            id=handle;
            return 0;
        }
        return 0xd8600413; // out of handles
    }
public:
    U duplicateThread(U source,U& id){
        Lock lock(mutex);
        if(source!=0xffff8000u){
            auto* e=find(source);
            if(!e || e->mode!=thread)return invalid;
        }
        return allocate(thread,id);
    }
    U create(U mode,U& id){
        if(mode>2)return range;
        Lock lock(mutex);
        return allocate(mode,id);
    }
    U set(U id,bool on){
        Lock lock(mutex);
        auto* e=find(id);
        if(!e || e->mode==thread)return invalid;
        // Pulse wakes current waiters only. Sticky remains set until cleared.
        if(on && e->mode==2)++e->generation;
        else e->signalled=on;
        if(on)changed.notify_all();
        return 0;
    }
    U close(U id){
        Lock lock(mutex);
        auto* e=find(id);
        if(!e)return invalid;
        *e={};
        changed.notify_all();
        return 0;
    }
    U wait(const U* ids,U count,bool all,int64_t ns,U& selected){
        Lock lock(mutex);
        if(count>events.size())return range;
        std::array<Wide,256> generation{};
        for(U i=0;i<count;++i){
            auto* e=find(ids[i]);
            if(!e)return invalid;
            generation[i]=e->generation;
        }
        bool closed=false;
        auto ready=[&]{
            U first=count,readyCount=0;
            for(U i=0;i<count;++i){
                auto* e=find(ids[i]);
                if(!e){closed=true;return true;}
                if(e->signalled || e->generation!=generation[i]){
                    first=std::min(first,i);
                    ++readyCount;
                }
            }
            if(all?readyCount!=count:first==count)return false;
            if(!all)selected=first;
            return true;
        };
        if(auto result=sleep(lock,ns,ready))return result;
        if(closed)return invalid;
        for(U i=0;i<count;++i)if(all || i==selected){
            auto& e=*find(ids[i]);
            if(!e.mode)e.signalled=false;
        }
        return 0;
    }
    // Waiters are stack objects whose lifetime is bounded by this lock.
    // The comparison, optional decrement and registration must be atomic
    // with respect to notification to avoid a lost wakeup.
    U address(Memory& memory,U word,U op,int32_t threshold,int64_t ns){
        if(word%4 || !memory.at(word,4) || op>4)return range;
        Lock lock(mutex);
        if(!op){notify(word,threshold);return 0;}
        U value=memory.get(word);
        if(std::bit_cast<int32_t>(value)>=threshold)return op>=3?timeout:0;
        if(op==2 || op==4)memory.put(word,value-1);
        Waiter w{word};
        waiting.push_back(&w);
        U result=sleep(lock,op>=3?ns:-1,[&]{return w.notified;});
        waiting.erase(std::find(waiting.begin(),waiting.end(),&w));
        return result;
    }
    bool signal(Memory& memory,U word){
        if(word%4 || !memory.at(word,4))return false;
        Lock lock(mutex);
        const U state=memory.get(word);
        if(state==U(-1) || state==U(-2)){
            memory.put(word,state==U(-2));
            notify(word,state==U(-2)?-1:1);
        }
        return true;
    }
};
}
