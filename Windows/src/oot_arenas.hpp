// SPDX-License-Identifier: GPL-2.0-or-later
// Startup-only owner for the original game's first arena and its callback.
// Later, the complete platform takes ownership of the display and pools.
port::GameHeaps heaps;
port::AssetPool pools[2];
const Program* program{};
using Memory=port::Memory;
static constexpr U heapLimit=Memory::heapLimit;
U linear{},normal{},allocated=0x4cb000;
bool resizeHeap(bool contiguous,U size) {
    U& current=contiguous?linear:normal;
    if(current || size>heapLimit-allocated || !ram.resize(contiguous,size))return false;
    current=size;
    allocated+=size;
    return true;
}
bool callback(Context& c,U address,U arg,U& result) {
    auto child=c;
    child.remaining=1000000;
    child.r[0]=arg;
    child.r[14]=0xfffffff0;
    auto status=program->run(child,address,0xfffffff0);
    if(status!=ok || child.r[13]!=c.r[13]){
        std::printf("Arena callback stopped at %08x service %x, status %u\n",child.fault_pc,child.svc,U(status));
        return false;
    }
    result=child.r[0];
    return true;
}
bool openPool(Context& c) {
    auto r=c.r;
    if(r[0]!=0x565500 && r[0]!=0x5a2e3c)return false;
    auto& target=pools[r[0]==0x5a2e3c];
    if(target.lockAddress())return false;
    U owner=ram.get(0x54aa10);
    U depth{},lock{};
    if(!ram.at(owner,0x64)|| !events.enter(ram,owner+0x58,c.tls,depth))return false;
    bool success=heaps.allocate(ram,owner,12,4,0,0,0,lock);
    if(!events.leave(ram,owner+0x58,c.tls,depth) || !success || !lock)return false;
    ram.put(lock,1);ram.put(lock+4,0);ram.put(lock+8,0);
    return target.open(ram,r[0],r[1],r[2],lock);
}
#include "oot_arenas.inc"
