// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/events.hpp"
namespace saria {
// Run compiled SDK workers to their next blocking boundary with one RAM
// owner. Only an actual event or matching arbiter signal can resume a wait.
class StartupThreads {
    enum class State { Runnable, Event, Address };
    struct Task {
        Context cpu{};
        U pc{},key{};
        State state{};
    };
    std::array<Task,16> tasks{};
    unsigned current{},count=1;
    void save(Context& c,U resume,State state,U key){
        c.exclusive_width=0;
        tasks[current]={c,resume,key,state};
    }
    bool schedule(Context& c,U& pc){
        for(unsigned i=1;i<count;i++){
            auto next=(current+i)%count;
            auto& task=tasks[next];
            if(task.state!=State::Runnable)continue;
            c=task.cpu;pc=task.pc;current=next;
            return true;
        }
        return false;
    }
public:
    unsigned index()const{return current;}
    U parkedOn(U key)const{
        for(auto& t:tasks)if(t.state==State::Event && t.key==key)return t.pc;
        return 0;
    }
    bool launch(Context& c,U& pc,port::Memory& ram,port::Events& events){
        auto& r=c.r;
        Context child{};
        if(count==tasks.size() || r[1]!=0x12a134 || (r[3]&7) || r[3]<512 ||
           !ram.at(r[3]-512,512) || !ram.at(r[2],20) || !ram.attach(child))return false;
        U id{};
        if(events.duplicateThread(0xffff8000,id))return false;
        child.uniform_rows=c.uniform_rows;child.opaque=c.opaque;child.native_call=c.native_call;child.scheduled=true;
        child.tls+=count*0x200;child.r[13]=r[3];child.r[0]=r[2];child.remaining=3000000;
        printf("SDK thread %u entry=%x stack=%x tls=%x\n",count,ram.get(r[2]+4),r[3],child.tls);
        U entry=r[1];r[1]=id;r[0]=0;
        save(c,pc,State::Runnable,0);current=count++;c=child;pc=entry;
        return true;
    }
    bool wait(Context& c,U& pc,port::Events& events){
        auto& r=c.r;U choice{};
        U result=events.wait(r,1,false,0,choice);
        if(result!=port::Events::timeout || !(r[2]|r[3])){r[0]=result;return true;}
        if(r[2]!=~0u || r[3]!=~0u)return false;
        save(c,pc,State::Event,r[0]);
        return schedule(c,pc);
    }
    void signal(U key,port::Events& events){
        for(auto& t:tasks)if(t.state==State::Event && t.key==key){
            U choice{};
            if(events.wait(&key,1,false,0,choice))break;
            t.state=State::Runnable;t.cpu.r[0]=0;
        }
    }
    bool arbiter(Context& c,U& pc,port::Memory& ram,port::Events& events){
        auto& r=c.r;
        if(r[0]!=port::Events::arbiter || r[1]%4 || !ram.at(r[1],4))return false;
        auto threshold=std::bit_cast<int32_t>(r[3]);
        if(r[2]==0){
            r[0]=events.address(ram,r[1],0,threshold,0);
            if(r[0])return false;
            for(auto& t:tasks)if(threshold && t.state==State::Address && t.key==r[1]){
                t.state=State::Runnable;t.cpu.r[0]=0;
                if(threshold>0)--threshold;
            }
            return true;
        }
        if(r[2]>2)return false;
        U value=ram.get(r[1]);
        if(std::bit_cast<int32_t>(value)>=threshold){r[0]=0;return true;}
        if(r[2]==2)ram.put(r[1],value-1);
        save(c,pc,State::Address,r[1]);
        return schedule(c,pc);
    }
};
}
