// SPDX-License-Identifier: GPL-2.0-or-later
#define SARIA_EMBED_HOST
#include "startup_host.cpp"
#include <cassert>
// This isolated service test never launches a worker or a GPU transfer.
namespace saria {
extern "C" Status saria_start(Context*, U) {std::abort();}
bool detile(const unsigned char*,unsigned char*) {std::abort();}
}

int main() {
    Host host;
    Host::Task task(&host,0);
    const U buf=task.c.tls+128;
    auto read=[&](U address){
        U v;std::memcpy(&v,host.ram.data()+address-Host::base,4);return v;
    };
    auto send=[&](U handle,std::initializer_list<U> request) {
        task.c.r[0]=handle;
        U p=buf;
        for(auto value:request) {assert(host.store(p,value));p+=4;}
        return host.service(task,0x32,task.c.r);
    };
    U port=host.create(Host::Port);
    host.registered=true;
    assert(send(port,{0x50100,0x3a707364,0x5053443a,8,0}));
    U audio=read(buf+12),addr=Host::base+0x200;
    assert(host.lookup(audio)==Host::Audio);
    assert(!send(audio,{0x1100c2,0xbe0c,255,255,0xbe0ca,addr}));
    assert(!host.loaded);
    assert(host.store(addr+256,0x31505344));
    assert(send(audio,{0x1100c2,0xbe0c,255,255,0xbe0ca,addr}));
    U event=host.event();
    assert(send(audio,{0x150082,2,2,0,event}));
    assert(send(audio,{0x160000}));
    assert(send(audio,{0x170040,0x2000}));
    assert(send(audio,{0xd0082,2,4,0x10402,addr}));
    assert(send(audio,{0x70040,0x4000}));
    assert(host.signals.at(event-0x8000));
    assert(host.store(buf+256,0x8002));
    assert(host.store(buf+260,addr));
    assert(!send(audio,{0x1000c0,2,0,30}));
    assert(host.pipe_pos==0);
    assert(send(audio,{0x1000c0,2,0,0x10002}));
    assert(read(addr)==15);
    assert(host.store(buf+256,0x78002));
    assert(send(audio,{0x1000c0,2,0,30}));
    assert(read(addr)==0x9e92bfff && host.pipe_pos==32);
    assert(send(audio,{0xc0040,0x1bfff}) && read(buf+8)==0x1ff77ffe);
    assert(!send(audio,{0xc0040,0x20000}));
    U list[]={0,0xf0232,4,0xf0228,1,0xf022f,0x12345678,0xf0010};
    assert(!host.pica.submit(reinterpret_cast<unsigned char*>(list),sizeof(list)));
    assert(host.pica.blocked==0x22f && host.pica.vertices==4 && host.pica.writes.empty());
    std::puts("DSP startup, pipe bounds and pending indexed draw passed");
}
