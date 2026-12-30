// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "memory.hpp"
#include <cstring>
#include <optional>
#include <span>

namespace saria::port {
struct PlusMemory {
    Memory& ram;
    // Retail glyphs have no separate pre-rendered name-outline atlas.
    bool HasNameOutline(U)const{return false;}
    std::optional<U> Read(U at)const{
        if(!ram.at(at,4))return {};
        return ram.get(at);
    }
    void Write(U at,U value){ram.put(at,value);}
    void Write8(U at,unsigned char value){if(auto p=ram.at(at,1))*p=value;}
    bool Mapped(U at,U n)const{return n && ram.at(at,n);}
    auto GetPointer(U at)const{return ram.at(at,1);}
    bool ReadWords(U at,std::span<U> values)const{
        auto p=ram.at(at,values.size_bytes());
        if(!p)return false;
        std::memcpy(values.data(),p,values.size_bytes());
        return true;
    }
    template<class T> bool store(U at,std::span<const T> values){
        auto p=ram.at(at,values.size_bytes());
        if(!p)return false;
        std::memcpy(p,values.data(),values.size_bytes());
        return true;
    }
    bool WriteWords(U at,std::span<const U> values){return store(at,values);}
    bool WriteFloats(U at,std::span<const float> values){return store(at,values);}
};
}
