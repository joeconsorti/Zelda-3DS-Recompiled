// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "native.hpp"
#include <stdexcept>
#include <sys/mman.h>
namespace saria::phone {
// Accept only compiler-owned output or the exact pinned revision digest.
struct Executable {
    void* memory;
    size_t bytes;
    std::span<const U> offsets;
    Executable(std::span<const U> table,std::span<const U> words):
        bytes(words.size_bytes()),offsets(table) {
        if(!bytes||table.empty())throw std::runtime_error("Empty native module");
        for(U off:table) if(off!=~0u&&((off&3)||off>=bytes))throw std::runtime_error("Bad offset");
        memory=mmap(nullptr,bytes,PROT_READ|PROT_WRITE,MAP_ANONYMOUS|MAP_PRIVATE,-1,0);
        if(memory==MAP_FAILED)throw std::runtime_error("Native allocation failed");
        std::memcpy(memory,words.data(),bytes);
        auto p=static_cast<char*>(memory);
        __builtin___clear_cache(p,p+bytes);
        if(mprotect(memory,bytes,PROT_READ|PROT_EXEC)!=0) {
            munmap(memory,bytes);
            throw std::runtime_error("Device denied executable mapping");
        }
    }
    Executable(const Executable&)=delete;
    ~Executable(){munmap(memory,bytes);}
    Status run(Context* c,U pc) const {
        if(!c||(!c->ram&&!c->access)||Wide(c->base)+c->size>(1ull<<32))return invalid_input;
        c->fault_pc=c->missing_target=0;
        return phone_enter(c,offsets.data(),static_cast<const U*>(memory),U(offsets.size()),pc);
    }
};
}
