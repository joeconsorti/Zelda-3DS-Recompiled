// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include <algorithm>
#include <cmath>
#include <array>
#include <mutex>
namespace saria::port {
inline Wide padSample(U buttons,float x,float y,float dead=.12f) {
    if(!std::isfinite(x) || !std::isfinite(y))x=y=0;
    const float length=std::hypot(x,y);
    const float scale=length<=dead?0:std::min((length-dead)/(1.f-dead),1.f)*156.f/length;
    const int dx=std::lround(x*scale),dy=std::lround(-y*scale);
    if(dx>40 && std::abs(dy)<dx*2)buttons|=1u<<28;
    if(dx<-40 && std::abs(dy)<-dx*2)buttons|=1u<<29;
    if(dy>40 && std::abs(dx)<dy*2)buttons|=1u<<30;
    if(dy<-40 && std::abs(dx)<-dy*2)buttons|=1u<<31;
    return buttons|(Wide(uint16_t(dx))<<32)|(Wide(uint16_t(dy))<<48);
}
inline U touchSample(int x,int y,bool down) {
    if(!down || x<0 || y<0 || x>=320 || y>=240)return 0;
    return 0x80000000u|U(x)|(U(y)<<16);
}

// The UI and game run on different threads. Preserve brief taps between
// game reads, without queuing every analog update from a high-rate device.
class Controls {
    template<class T,U mask> struct Stream {
        T current{};
        std::array<T,4> pending{};
        unsigned count{};
        void push(T value){
            auto& last=count?pending[count-1]:current;
            if(!((last^value)&mask)){last=value;return;}
            // Backlogged UI input (e.g. a loading screen) must never
            // hold a button down for an unbounded number of frames.
            if(count==pending.size())count=0;
            pending[count++]=value;
        }
        T read(){
            if(count){
                current=pending[0];
                --count;
                for(unsigned i=0;i<count;++i)pending[i]=pending[i+1];
            }
            return current;
        }
    };
    std::mutex mutex;
    Stream<Wide,0x3fff> pad;
    Stream<U,0x80000000> touch;
    // A drag has two important samples even if both arrive between game
    // frames. Keep its first cell, most recent destination and release.
    struct Contact { U start{},end{}; bool began{},released{},delivered{},outside{}; };
    std::array<Contact,8> contacts{};
    U page{},head{},count{};
    bool ignore{},finger{},tabFinger{};
    U drop{},pendingTab{};
    void cancelMenu(){page=head=count=0;ignore=false;drop=pendingTab=0;}
    U previous{},epoch{};
public:
    void menuInput(Wide buttons,U active,U point,bool down,U shoulder=0,U tab=0){
        std::lock_guard lock(mutex);
        if(page!=active){cancelMenu();touch={};page=active;}
        // Capture only the initial press. A dragged item crossing a prompt
        // stays a drag, and holding a tab through a transition cannot repeat.
        const bool press=down && !finger;
        finger=down;
        if(press){
            tabFinger=shoulder || tab;
            pendingTab=tab>1?tab:0;
        }
        pad.push(buttons|(press?shoulder:0));
        if(tabFinger){
            if(!down)tabFinger=false;
            return;
        }
        if(!down)ignore=false;
        if(ignore || !page)return;
        auto& last=contacts[(head+count+contacts.size()-1)%contacts.size()];
        if(count && !last.released){
            if(!down)last.released=true;
            else{
                last.outside=!point;
                if(point && point!=last.end){last.end=point;last.delivered=false;}
            }
            return;
        }
        if(!down || !point)return;
        if(count==contacts.size()){ignore=true;return;}
        contacts[(head+count++)%contacts.size()]={point,point,false,false};
    }
    void publish(Wide buttons,U point){
        std::lock_guard lock(mutex);
        pad.push(buttons);
        cancelMenu();finger=tabFinger=false;
        touch.push(point);
    }
    void reset(){
        std::lock_guard lock(mutex);
        pad={};
        touch={};
        cancelMenu();finger=tabFinger=false;
        previous=0;
        ++epoch;
    }
    std::array<U,4> readPad(U* generation=nullptr,U* released=nullptr,U* tab=nullptr,bool deferTab=false){
        std::lock_guard lock(mutex);
        if(generation)*generation=epoch;
        if(released)*released=drop;
        drop=0;
        const Wide state=pad.read();
        // A tab touched during equip should fire on its first eligible
        // poll. Never defer across a page change, close or new contact.
        if(state&0x30f)pendingTab=0;
        if(tab)*tab=deferTab?0:pendingTab;
        if(!deferTab)pendingTab=0;
        const U buttons=U(state),last=previous;
        previous=buttons;
        return {buttons,buttons&~last,last&~buttons,U(state>>32)};
    }
    U readTouch(U active=0,bool items=false){
        std::lock_guard lock(mutex);
        if(page!=active)cancelMenu();
        if(!count)return touch.read();
        auto& item=contacts[head];
        if(!item.began){item.began=true;return item.start;}
        if(!item.delivered && item.start!=item.end){item.delivered=true;return item.end;}
        if(!item.released)return item.end;
        // The original touch handler selects a cell but ignores releases on
        // the relocated slot rail. Defer the assignment until the next pad
        // poll, when the game has consumed the selection.
        const U x=item.start&65535,y=(item.start>>16)&255;
        if(items && !item.outside && x<256 && y<198 && (item.end&65535)>=256)
            drop=0x80000000u | (item.end&0xff0000) | (y<<8) | x;
        head=(head+1)%contacts.size();--count;
        return 0;
    }
};
}
