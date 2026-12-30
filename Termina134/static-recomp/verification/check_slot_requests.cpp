// SPDX-License-Identifier: GPL-2.0-or-later
// Build in place of fresh.cpp with the session test flags. Run in the
// prepared data directory with a new, nonexistent scratch path as argv[1].
#include "../fresh.cpp"
#include <filesystem>
#include <fstream>

int main(int argc,char** argv){
    using namespace saria::port;
    namespace fs=std::filesystem;
    if(argc!=2 || !fs::create_directory(argv[1]))return 2;
    const fs::path root=argv[1];
    auto t=readFile("entries.bin"),code=readFile("arm64.bin"),data=readFile("initial.bin");
    phone::Executable game(t,code);
    auto state=std::make_unique<Boot>();
    auto& b=*state;
    auto& ram=b.ram;
    Context c{};
    c.opaque=&b;c.native_call=Boot::handle;c.scheduled=true;c.remaining=300000000;
    assert(ram.attach(c) && data.size()*4<=c.size && b.saves.openDirectory(argv[1],true));
    memcpy(c.ram,data.data(),data.size()*4);
    b.requests.executable=&game;b.ready=true;b.mounted=true;
    auto request=[&](const char* name,U expected){
        // MM3D Rev 1 file select erase, through the original queue service.
        constexpr U obj=0x880000;
        c.r[13]=Memory::stackTop-32;c.r[0]=0x6f8188;c.r[1]=obj;c.svc=QueueAsset;
        ram.put(obj,0x63a268);ram.put(obj+8,~0u);ram.put(obj+24,0x1000000);
        memcpy(ram.at(obj+28,strlen(name)+1),name,strlen(name)+1);
        const auto before=b.saveCommits;
        b.classic.listed=true;
        assert(Boot::handle(c,QueueAsset,0x1f19b8)==0);
        assert(c.r[0]==1 && *ram.at(obj+24,1)==1 && ram.get(obj+8)==expected);
        assert(b.saveMounts==b.saveCloses && b.saveCommits==before+(expected==0));
        if(!expected)assert(!b.classic.listed);
    };
    ClassicStore::Bytes dataIn(ClassicStore::size),copy;
    memcpy(dataIn.data(),"MJR\x08",4);
    const auto crc=ClassicStore::checksum(dataIn);
    dataIn[ClassicStore::crc]=crc;dataIn[ClassicStore::crc+1]=crc>>8;
    for(unsigned i=0;i<3;++i){
        auto path=ClassicStore::paths[i];
        assert(b.saves.write(path,dataIn.data(),dataIn.size())==Saves::success);
        assert(b.saves.read(path,copy)==Saves::success && copy==dataIn);
        assert(b.saves.write(path,copy.data(),copy.size())==Saves::success);
        std::ofstream(root/ClassicStore::names[i]).put('x');
    }
    request("data:/save3.bin",0xd9004586u);
    request("data:/save0.binX",0xd9004586u);
    for(unsigned i=0;i<3;++i){
        const auto path=ClassicStore::paths[i];
        request(path,0);
        request(path,0xc8804478u);
        assert(!fs::exists(root/ClassicStore::names[i]));
        assert(b.saves.readRecoverable(path,copy)==Saves::missing);
        for(unsigned other=i+1;other<3;++other){
            assert(fs::exists(root/ClassicStore::names[other]));
            assert(b.saves.read(ClassicStore::paths[other],copy)==Saves::success && copy==dataIn);
        }
    }
    assert(b.saveCommits==3 && b.saveCloses==8 && fs::is_empty(root));
    puts("MM3D erase service, slot isolation, invalid paths, repeated erase and cleanup passed");
}
