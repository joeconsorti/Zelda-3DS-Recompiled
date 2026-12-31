// SPDX-License-Identifier: GPL-2.0-or-later
// Included after the shared native dispatch in fresh.cpp. The private
// installation and save directory are independent of the working directory.
static int driveLive(Boot&);
namespace saria::port {
void ReleaseSession::operator()(Platform* p)const{
    auto* boot=static_cast<Boot*>(p);
    if(boot)boot->audio.close();
    delete boot;
}
const Assets& sessionScene(const Platform& p){return static_cast<const Boot&>(p).graphics.sidecar;}
void sessionMapCommand(Platform& p,U command){
    static_cast<Boot&>(p).pause.mapCommand.store(command);
}
void sessionMenuTab(Platform& p,U page){
    static_cast<Boot&>(p).pause.tab.store(page,std::memory_order_relaxed);
}
bool sessionHiddenPulse(Platform& p){return static_cast<Boot&>(p).pause.skipHiddenPulse();}
bool sessionMenuHold(Platform& p){
    // During startup and loading the game issues empty presentation ticks.
    // Neither flip nor change the control surface until an upper view exists.
    if(!p.frame.mainFinished){
        static_cast<Boot&>(p).pause.hiddenPulses=0;
        return true;
    }
    return static_cast<Boot&>(p).pause.present(PlusMemory{p.ram},p.frame);
}
void trimSession(Platform& p){
    auto& graphics=static_cast<Boot&>(p).graphics;
    graphics.scene.trim();
#ifdef _WIN32
    graphics.ui.livePixels.clear();
    graphics.sprites.livePixels.clear();
#endif
}
LiveSession openSession(const char* files,VerifyInput verify,void* user,unsigned seed){
    if(!files || !*files || !verify)return {};
    try{
        auto b=std::make_unique<Boot>();
        std::string root=std::string(files)+"/mm3d/";
        auto read=[&](const char* name,size_t bytes,auto& out){
            std::ifstream stream(root+name,std::ios::binary|std::ios::ate);
            if(!stream || stream.tellg()!=std::streamoff(bytes))return false;
            out.resize(bytes/sizeof(out[0]));
            stream.seekg(0);
            return stream.read(reinterpret_cast<char*>(out.data()),bytes) &&
                   verify(user,name,out.data(),bytes);
        };
        std::vector<U> code;
        if(!read("entries.bin",SARIA_ENTRY_COUNT*4,b->table) ||
           !read("arm64.bin",30238780,code) ||
           !read("initial.bin",5967872,b->initial) ||
           !read("thumb.txt",137056,b->thumbTable))return {};
        if(!b->pack.open((root+"pack").c_str()))return {};
        b->assets=b->pack.view();
        std::string saveDir(files);
#ifndef _WIN32
        if(seed)saveDir+="/random-"+std::to_string(seed);
#endif
        if(b->pack.count()!=6388 || !b->graphics.open(*b,(root+"scene.bin").c_str(),true) ||
           !b->saves.openDirectory(saveDir.c_str(),true))return {};
        b->mods.mount(files,b->assets,b->graphics.sidecar,true);
        b->mods.shuffle.init(b->assets,true,seed);
        auto& scene=b->graphics.scene;
        scene.recoveryOwner=b.get();
        scene.recovered=[](void* owner,const char* what,U id,U detail){
            static_cast<Boot*>(owner)->renderEvent(RenderJournal::Recovery,what,0x5e9484,id,detail);
        };
        try{
            scene.stream=std::make_unique<SceneStream>(scene.compiled.data,scene.payloadEnd,
                scene.shapes,scene.shapeCount,scene.images,scene.imageCount);
            b->prefetchArchive=[](Platform& app,const unsigned char* data,Wide size){
                const auto address=reinterpret_cast<uintptr_t>(data);
                const auto base=reinterpret_cast<uintptr_t>(app.assets.data);
                if(address<base || address-base>=app.assets.bytes || size>app.assets.bytes-(address-base))return;
                static_cast<Boot&>(app).graphics.scene.stream->enqueue(U(address-base),address-base+size);
            };
        }catch(const std::system_error&){ /* synchronous path stays available */ }
        b->module=std::make_unique<phone::Executable>(b->table,code);
        return LiveSession(b.release());
    }catch(const std::exception& e){
        std::fprintf(stderr,"MM3D session load failed: %s\n",e.what());
        return {};
    }
}
void sessionOrbit(Platform& p,bool enabled,float x,float y){
    auto& cam=static_cast<Boot&>(p).camera;
    static_cast<Boot&>(p).dek.aim.sample(x,y);
    cam.orbitEnabled=enabled;
    cam.secondary=enabled?padSample(0,x,y):0;
}
bool sessionFov(Platform& p,unsigned degrees){
    auto& b=static_cast<Boot&>(p);
    return b.camera.degrees==degrees || b.camera.configure(b.ram,degrees);
}
Status playSession(Platform& p,RequestName request){
    auto& b=static_cast<Boot&>(p);
    if(!p.present || b.requests.executable)return invalid_input;
    b.requestName=request;
    try{
        const auto result=driveLive(b);
#ifndef __ANDROID__
        if(auto& stream=b.graphics.scene.stream)
            printf("Stream prepared=%u hits=%u advised=%llu\n",stream->prepared.load(),stream->hits.load(),
                   (unsigned long long)stream->advised.load());
        printf("DekUI camera published=%u queries=%u returns=%u responses=%u\n",b.camera.publications,b.camera.queries,b.camera.returns,b.camera.responses);
#endif
        if(!result)b.reason="session ended";
        return result>=0 && result<=int(timeslice)?Status(result):host_failure;
    }catch(const std::exception&){
        b.reason="MM3D runtime exception";
        return host_failure;
    }
}
}
static int driveLive(Boot& boot){
    auto& ram=boot.ram;
    auto& c=boot.main;
    c.opaque=&boot;c.native_call=Boot::handle;
    auto& t=boot.table;
    auto& data=boot.initial;
    auto& game=*boot.module;
    std::istringstream targets(boot.thumbTable);
