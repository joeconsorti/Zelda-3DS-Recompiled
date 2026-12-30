// SPDX-License-Identifier: GPL-2.0-or-later
#include <cstdio>
#include <cstdlib>
#include "../mm_rewind.hpp"
#include <cassert>
#include <filesystem>
#include <optional>
#include <map>

using namespace saria::port;
struct Fixture {
    std::map<unsigned,unsigned> words;
    ClassicStore::Bytes image;
    bool Mapped(unsigned at,unsigned n){
        return at==0x7751d8 ? image.size()==n : words.contains(at);
    }
    unsigned char* GetPointer(unsigned at){assert(at==0x7751d8);return image.data();}
    std::optional<unsigned> Read(unsigned at){
        if(!words.contains(at))return {};
        return words[at];
    }
    void Write(unsigned at,unsigned value){words[at]=value;}
};
ClassicStore::Bytes snapshot(bool owl,unsigned char seed){
    ClassicStore::Bytes b(ClassicStore::size,seed);
    b[0]='M';b[1]='J';b[2]='R';b[3]=8;b[ClassicStore::owl]=owl;
    auto crc=ClassicStore::checksum(b);
    b[ClassicStore::crc]=crc;b[ClassicStore::crc+1]=crc>>8;
    return b;
}
// Simulate the two DayTelop entries. The full ARM replay separately
// executes the native constructor and validates its actual bytes on disk.
void rewind_guards(Saves& fs){
    constexpr unsigned root=0x710000,play=0x740000,pc=0x15d6ec;
    Memory ram;
    PlusMemory m{ram};
    saria::Context c{};
    assert(ram.attach(c));
    m.Write(0x72f5c0,root);
    m.Write(0x7751ec,0);m.Write(0x7751f8,0x4000);
    MM3D::ClassicSaving::enabled=true;
    for(unsigned slot=0;slot<3;++slot){
        ClassicStore store{slot,fs};
        auto before=snapshot(false,20+slot),after=snapshot(false,40+slot);
        assert(fs.write(store.paths[slot],before.data(),before.size())==Saves::success);
        m.Write(0x7887f0,slot);
        m.Write(root+0x16c,play);m.Write(play+0x13c,0x402);
        Rewind r;
        c.r[0]=0x765430;c.r[14]=0x132098;
        auto skip=[&]{
            assert(r.enter(m,fs,c,pc) && c.continuation==pc+4 && c.r[4]==c.r[0] && !r.stack);
            ClassicStore::Bytes loaded;assert(store.native(loaded) && loaded==before);
        };
        r.confirm(m,play,0x15);skip();
        r.confirm(m,play,0x16);m.Write(0x7887f0,(slot+1)%3);skip();m.Write(0x7887f0,slot);
        r.confirm(m,play,0x16);m.Write(0x7751ec,1);skip();m.Write(0x7751ec,0);
        r.confirm(m,play,0x16);MM3D::ClassicSaving::enabled=false;r.observe(m);
        MM3D::ClassicSaving::enabled=true;skip();
        r.confirm(m,play,0x16);m.Write(play+0x13c,0x602);r.observe(m);m.Write(play+0x13c,0x402);skip();
        r.confirm(m,play,0x16);for(int i=0;i<=1800;++i)r.observe(m);skip();
        r.confirm(m,play,0x16);m.Write(root+0x16c,0);r.observe(m);
        m.Write(root+0x16c,play+0x1000);r.observe(m);
        assert(r.enter(m,fs,c,pc) && c.continuation==0x188114 && c.r[14]==pc);
        assert(c.r[13]==Memory::stackTop-Rewind::space && m.Read(c.r[13]+8)==c.r[13]+24);
        std::memcpy(m.GetPointer(c.r[13]+24),after.data(),after.size());
        assert(r.enter(m,fs,c,pc) && c.r[13]==Memory::stackTop && c.r[14]==0x132098);
        assert(c.r[0]==0x765430 && c.r[4]==c.r[0] && c.continuation==pc+4);
        assert(r.enter(m,fs,c,pc) && c.continuation==pc+4 && !r.stack);
        ClassicStore::Bytes loaded;
        assert(store.native(loaded) && loaded==after && store.load(loaded));
    }
    puts("Rewind: 3 slots, owner teardown, wrong song, file change, ordinary dawn, disabled, timeout and single commit passed");
}
int main(int argc,char** argv){
    assert(argc==2);
    Fixture m;
    Saves fs;
    assert(fs.openDirectory(argv[1],true));
    ClassicStore::Bytes data,base=snapshot(false,12),owl=snapshot(true,42),other=snapshot(true,48);
    assert(fs.read("data:/.cycle0.v1",data)==Saves::error);
    assert(!ClassicStore::valid({}));
    constexpr unsigned ctx=0x123400,cycle=ctx+0x148,statue=ctx+0x3bec;
    m.words[ctx+0x13c]=0x402;m.words[ctx+0x10c]=1;
    for(unsigned i=0;i<3;++i){
        m.words[0x7887f0]=i;m.words[ctx+0x13c]=0x402;
        ClassicStore store{i,fs};
        auto write=[&](const auto& b){
            assert(fs.write(store.paths[i],b.data(),b.size())==Saves::success);
        };
        ClassicSession s;
        write(base);
        MM3D::ClassicSaving::enabled=false;
        s.begin(m,fs,cycle,0x16f558,ctx);
        assert(!s.writer);
        MM3D::ClassicSaving::enabled=true;
        s.begin(m,fs,statue,0x4bfd78,ctx);assert(!s.writer);
        s.begin(m,fs,cycle,0x16f558,ctx);s.finish(m,fs,cycle);
        assert(!store.load(data));
        s.begin(m,fs,cycle,0x16f558,ctx);s.success=true;s.finish(m,fs,cycle);
        assert(store.load(data));
        s.begin(m,fs,statue,0x43fb2c,ctx);assert(!s.writer);
        s.begin(m,fs,statue,0x4bfd78,ctx);assert(s.writer==statue);
        auto bad=owl;bad[301]^=1;write(bad);
        s.success=true;s.finish(m,fs,statue);assert(!s.quit);
        write(base);s.begin(m,fs,statue,0x4bfd78,ctx);write(owl);
        s.success=true;s.finish(m,fs,statue);
        for(int n=0;n<19;++n)assert(!s.tick(m,ctx));
        assert(m.words[ctx+0x13c]==0x402);
        assert(s.tick(m,ctx) && !s.tick(m,ctx));assert(m.words[ctx+0x13c]==0x402);
        assert(!store.resume(other));
        write(other);assert(!store.resume(owl));assert(!store.resume(other));
        write(owl);m.image=owl;
        constexpr unsigned manager=0x8400000;
        m.words[0x72f5c0]=manager;m.words[manager]=1;m.words[manager+0x16c]=ctx;
        m.words[ctx]=1;m.words[ctx+0x4a8]=ctx;m.words[ctx+0x20dc]=0;
        s.loaded=true;s.stageLoad(m,0x7751d8);
        assert(!s.enterPlay(m,fs) && store.native(data) && data==owl);
        m.words[0x7887f0]=(i+1)%3;
        assert(!s.enterPlay(m,fs) && s.arrival.empty());
        m.words[0x7887f0]=i;
        m.words[ctx+0x20dc]=0x9000000;
        assert(!s.enterPlay(m,fs) && store.native(data) && data==owl);
        s.loaded=true;s.stageLoad(m,0x7751d8);
        assert(s.enterPlay(m,fs) && !s.enterPlay(m,fs));
        assert(store.native(data) && data==base);
        write(owl);assert(!store.resume(owl));
    }
    rewind_guards(fs);
    ClassicStore source{0,fs},target{1,fs},third{2,fs};
    ClassicStore::Bytes permanent;
    assert(source.native(permanent) && source.prepare(data));
    assert(fs.write(source.paths[0],owl.data(),owl.size())==Saves::success);
    assert(source.finish(true,data));
    assert(fs.write(source.paths[1],other.data(),other.size())==Saves::success);
    constexpr unsigned sp=0x100200,owner=0x8009000;
    m.words[sp]=owner;m.words[sp+12]=0x5b8138;m.words[owner]=0x63a570;
    m.words[0x63a570]=0x5bbe00;m.words[owner+0x5c0]=0;m.words[owner+0x5c8]=1;
    assert(!ClassicStore::copyCompleted(m,fs,sp));
    m.words[0x5b8134]=0xebef4aab;
    assert(ClassicStore::copyCompleted(m,fs,sp));
    ClassicSession menu;
    assert(menu.markers(fs,true)==3 && menu.markers(fs,false)==0);
    assert(!source.copyTo(0) && !source.copyTo(3));
    assert(!target.resume(owl) && target.resume(other));
    assert(menu.markers(fs,true)==1 && menu.markers(fs,false)==0);
    assert(source.native(data) && data==owl && source.resume(owl));
    assert(!menu.markers(fs,true));
    assert(target.native(data) && data==permanent);
    auto newBase=snapshot(false,101);
    assert(fs.write(source.paths[2],newBase.data(),newBase.size())==Saves::success);
    assert(target.copyTo(2) && third.prepare(data));
    assert(fs.write(source.paths[1],base.data(),base.size())==Saves::success);
    assert(target.copyTo(2) && !third.load(data));
    assert(third.native(data) && data==newBase);
    puts("Classic copy: caller guard, pending and permanent copies, independent resume and stale record retirement passed");
    puts("Classic saves: 3 slots, verified cycle, failed writer, corrupted/foreign snapshots, title, preview cancellation, slot switch and one-shot resume passed");
}
