// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "memory.hpp"
#include <list>
#include <string>

namespace saria::port {
// The Android pack owns the bytes for the whole session. The title's
// optional file cache holds immutable slices, and callers receive their
// own writable copies. No file worker can retain an entry after a read.
class RomCache {
    static constexpr U header=0x50c0b8, enabled=0x50c0cc;
    struct Entry {
        U key;
        std::string name;
        const unsigned char* data;
        U bytes,charge;
    };
    std::list<Entry> recent;
    U address{},capacity{},used{};
    bool active{};
public:
    bool open(Memory& ram,U base,U bytes){
        const U padding=(-base)&15;
        if(bytes<padding+48 || !ram.at(base,bytes))return false;
        clear();
        address=base+padding;
        capacity=(bytes-padding)&~15u;
        // Keep the reservation visible to the game's memory accounting.
        // The opaque free list and synchronization objects are host-owned.
        return ram.put(header,address) && ram.put(header+4,capacity) && ram.put(header+8,1);
    }
    bool enable(Memory& ram){
        if(!capacity)return false;
        active=true;
        *ram.at(enabled,1)=1;
        return true;
    }
    void clear(){
        recent.clear();
        used=0;
    }
    void close(Memory& ram){
        active=false;
        clear();
        address=capacity=0;
        *ram.at(enabled,1)=0;
        std::memset(ram.at(header,12),0,12);
    }
    void discard(Memory& ram,U first,U end){
        if(capacity && first<address+capacity && end>address)close(ram);
    }
    const unsigned char* lookup(U key,const std::string& name,Wide& bytes){
        if(active)for(auto it=recent.begin();it!=recent.end();++it){
            if(it->key!=key || it->name!=name)continue;
            bytes=it->bytes;
            recent.splice(recent.begin(),recent,it);
            return recent.front().data;
        }
        return nullptr;
    }
    void remember(U key,const std::string& name,const unsigned char* data,U bytes){
        if(!active || !data || !bytes || Wide(bytes)+48>capacity)return;
        // US archive entries include a 0x30-byte header and 16-byte
        // alignment. Charge this amount without duplicating mapped bytes.
        const U charge=((bytes+15)&~15u)+48;
        while(used>capacity-charge){
            used-=recent.back().charge;
            recent.pop_back();
        }
        recent.push_front({key,name,data,bytes,charge});
        used+=charge;
    }
};
}
