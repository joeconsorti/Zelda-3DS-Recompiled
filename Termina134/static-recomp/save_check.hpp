// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/platform.hpp"
#include <cassert>
#include <memory>

namespace saria::port {
// Only call with an empty, private test directory.
inline int verifySaves(const char* path){
    auto engine=std::make_unique<Platform>();
    auto& app=*engine;
    Context ctx{};
    auto& ram=app.ram;
    assert(ram.attach(ctx) && app.saves.openDirectory(path,true));
    auto& r=ctx.r;
    constexpr U stream=0x700000,info=stream+32,name=stream+64,source=stream+256,dest=stream+512;
    r[13]-=16;
    std::vector<unsigned char> bytes;
    for(U i=0;i<256;++i)*ram.at(source+i,1)=(i*39+77)&255;
    for(U k=0;k<3;k++){
        std::u16string file=u"data:/save0.bin";
        file[10]+=k;
        auto path8=std::string(file.begin(),file.end());
        assert(app.saves.read(path8,bytes)==Saves::missing);
        std::memcpy(ram.at(name,2*file.size()+2),file.c_str(),2*file.size()+2);
        auto open=[&](U mode){
            ctx.svc=FileOpen;r[0]=stream;r[1]=name;r[2]=mode;
            std::memset(ram.at(stream,20),0,20);
            return app.fileRequest(ctx) && !r[0];
        };
        assert(open(6));U oldHandle=ram.get(stream);
        ctx.svc=StreamWrite;r[0]=stream;r[1]=info;r[2]=source;r[3]=256;ram.put(r[13],0);
        assert(app.streamRequest(ctx) && !r[0] && ram.get(info)==256);
        assert(app.flushSaves());
        ctx.svc=FileClose;r[0]=oldHandle;
        assert(app.fileRequest(ctx) && !r[0] && !app.lookupFile(oldHandle));
        assert(open(1) && ram.get(stream)!=oldHandle && !app.lookupFile(oldHandle));
        ctx.svc=StreamLength;r[0]=stream;r[1]=info;
        assert(app.streamRequest(ctx) && !r[0] && ram.get(info)==256);
        ctx.svc=StreamRead;r[0]=stream;r[1]=info;r[2]=dest;r[3]=256;
        assert(app.streamRequest(ctx) && !r[0] && ram.get(info)==256);
        assert(!std::memcmp(ram.at(source,256),ram.at(dest,256),256));
        ctx.svc=FileClose;r[0]=ram.get(stream);
        assert(app.fileRequest(ctx) && !r[0]);
        assert(app.saves.erase(path8)==Saves::success);
        assert(app.saves.read(path8,bytes)==Saves::missing);
    }
    assert(app.saves.read("data:/../save0.bin",bytes)==Saves::error);
    assert(app.saves.read("data:/save00.bin",bytes)==Saves::error);
    assert(app.saves.read("data:/save3.bin",bytes)==Saves::error);
    puts("All three private save slots round-tripped, stale handles and out-of-scope paths refused");
    return 0;
}
}
