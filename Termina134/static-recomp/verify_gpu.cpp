// SPDX-License-Identifier: GPL-2.0-or-later
// Host-only readback for native frame dumps produced by RenderCheck.
#include "port/render/device.hpp"
#include "port/interpolation.hpp"
#include "mm_overlay.hpp"
#ifdef MM_DEK_TEXT
#include "mm_hd.hpp"
#include "mm_inventory_skin.hpp"
#endif
#include <fstream>
#include <chrono>
#include <map>
#include <string>
#include <iostream>
#include <filesystem>
#include <sstream>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
using namespace saria;
using namespace saria::port;
extern "C" const U* saria_shader(const char* name,U* bytes){
    static std::map<std::string,std::vector<U>> modules;
    auto& m=modules[name];
    if(m.empty()){
        std::ifstream in(std::string(name)+".spv",std::ios::binary|std::ios::ate);
        if(!in || in.tellg()<20 || in.tellg()%4)return nullptr;
        m.resize(size_t(in.tellg())/4);in.seekg(0);
        if(!in.read(reinterpret_cast<char*>(m.data()),m.size()*4))return nullptr;
    }
    *bytes=U(m.size()*4);
    return m.data();
}
struct Prepared {
    Assets assets{};
    bool open(){
        int fd=::open("scene.bin",O_RDONLY);
        if(fd<0)return false;
        const auto sz=lseek(fd,0,SEEK_END);
        if(sz<32){close(fd);return false;}
        auto* data=mmap(nullptr,sz,PROT_READ,MAP_PRIVATE,fd,0);
        close(fd);
        if(data==MAP_FAILED)return false;
        assets={static_cast<const unsigned char*>(data),0,Wide(sz)};
        return !memcmp(data,"MM10GPU1",8);
    }
    ~Prepared(){if(assets.data)munmap(const_cast<unsigned char*>(assets.data),assets.bytes);}
};
static bool load(Frame& f,const std::string& path){
    std::ifstream input(path,std::ios::binary);
    char tag[8];
    if(!input.read(tag,8))return false;
    U flags=0;
    if(!memcmp(tag,"MMFRAME2",8)){
        if(!input.read(reinterpret_cast<char*>(&flags),4) || (flags&0xfe))return false;
    }else if(memcmp(tag,"MMFRAME1",8))return false;
    auto read=[&](auto& v,U limit){
        U n;
        if(!input.read(reinterpret_cast<char*>(&n),4) || n>limit)return false;
        v.resize(n);
        return !n || bool(input.read(reinterpret_cast<char*>(v.data()),n*sizeof(v[0])));
    };
    f.clear();f.glowRequested=flags&1;f.upperClear=flags&0xffffff00;
    U page=0;
    if(std::ifstream(path+".page")>>page && (page<=Frame::GiveMask || page==Frame::FilePrompt))
        f.dekPage=Frame::Page(page);
    if(std::ifstream meta(path+".upper");meta){
        if(!(meta>>f.panelFrom>>f.gameplay>>f.pauseTabs>>f.startupPrompt))return false;
        f.pausePage=f.dekPage==Frame::Instrument?Frame::None:f.dekPage;
    }

    if(!read(f.draws,65536) || !read(f.pixels,4194304) ||
       !read(f.vertices,1048576) || !read(f.indices,1048576))return false;
    U meshes;
    if(!input.read(reinterpret_cast<char*>(&meshes),4) || meshes>f.draws.size())return false;
    for(U i=0;i<meshes;++i){
        auto g=std::make_shared<Geometry>();
        if(!read(g->vertices,65535) || !read(g->indices,65535))return false;
        for(auto id:g->indices)if(id>=g->vertices.size())return false;
        if(f.attachMesh(g)!=i+1)return false;
    }
    return input.peek()==EOF;
}
static int replay(Device& device,const std::vector<std::string>& captures);

// Dumps serialize the immutable geometry by value, losing the shared
// references used by the live cache. Only restore identity after a full
// content match for the same draw. Never change the number of mesh slots.
static void restoreMeshes(const Frame& prior,Frame& next){
    std::unordered_multimap<Wide,const Draw*> refs;
    auto key=[](const Draw& d){return Wide(d.marker)<<32 | d.firstIndex;};
    for(const auto& d:prior.draws){
        if(!d.mesh || d.mesh>prior.meshes.size() || !d.marker)continue;
        refs.emplace(key(d),&d);
    }
    for(const auto& d:next.draws){
        if(!d.mesh || d.mesh>next.meshes.size() || !d.marker)continue;
        auto [start,end]=refs.equal_range(key(d));
        auto& mesh=next.meshes[d.mesh-1];
        for(auto it=start;it!=end;++it){
            auto& old=prior.meshes[it->second->mesh-1];
            if(old==mesh)break;
            if(old->indices==mesh->indices && old->vertices.size()==mesh->vertices.size() &&
               !mesh->vertices.empty() && !memcmp(old->vertices.data(),mesh->vertices.data(),
                                                   mesh->vertices.size()*sizeof(Vertex))){
                mesh=old;break;
            }
        }
    }
}

// Place a constant white billboard above a real scene, without a depth
// write, as with a fairy. Its opaque center must stay white. At 50% only
// the background contribution may carry occlusion. Disable FXAA and bloom
// here: both intentionally sample neighboring colors after compositing.
static int checkLayers(Device& device,const char* name){
    Frame f;
    if(!load(f,name) || device.readbackBytes()!=400*240*4 ||
       !(device.features&(Device::Ambient|Device::Shadows)) ||
       (device.features&(Device::FXAA|Device::Bloom)))return 12;
    std::erase_if(f.draws,[](const Draw& d){return d.screen ||
        (!(d.params.flags&1) && !d.params.projection[3][2]);});
    if(!device.render(f))return 4;
    std::vector<unsigned char> base(device.pixels(),device.pixels()+device.readbackBytes());
    Draw d{};
    d.first=U(f.vertices.size());d.count=6;d.params.flags=2;
    d.params.texel=U(f.pixels.size());d.params.width=d.params.height=1;
    f.pixels.push_back(~0u);
    d.params.projection[1][0]=d.params.projection[0][1]=d.params.projection[3][2]=-1;
    d.params.projection[2][3]=-.5f;
    for(int k=0;k<3;++k)d.params.model[k][k]=1;
    for(unsigned k:{0,1,2,1,3,2}){
        auto& v=f.vertices.emplace_back();
        v.position[0]=(k&1)?.8f:-.8f;v.position[1]=(k&2)?.8f:-.8f;v.position[2]=-1;
        for(auto& c:v.color)c=1;
    }
    f.draws.push_back(d);
    for(float alpha:{1.f,.5f}){
        for(U k=d.first;k<d.first+6;++k)f.vertices[k].color[3]=alpha;
        if(!device.render(f))return 4;
        U failures=0,peak=0;
        for(int y=27;y<213;++y)for(int x=43;x<357;++x){
            U error=0;
            for(int c=0;c<3;++c){
                int k=4*(400*y+x)+c;
                int expected=std::lround(255*alpha+(1-alpha)*base[k]);
                error=std::max(error,U(std::abs(expected-int(device.pixels()[k]))));
            }
            failures+=error>1;peak=std::max(peak,error);
        }
        printf("Foreground alpha %.1f failures %u/58404 max error %u\n",alpha,failures,peak);
        if(failures)return 14;
    }
    return 0;
}

// Independent narrow-silhouette fixture. Use a real solid material for
// the receiver's lens and sun state, with a degenerate triangle so only
// the controlled depth-writing strips contribute color and depth.
static int checkPosts(Device& device,const char* name){
    Frame f;
    if(!load(f,name) || device.readbackBytes()!=400*240*4 ||
       !(device.features&(Device::Ambient|Device::Shadows)) ||
       (device.features&(Device::FXAA|Device::Bloom|Device::Grass)))return 12;
    Draw receiver{};
    for(auto& d:f.draws){
        if(d.screen || !(d.params.flags&materialFlag) || d.mode<SceneModes ||
           d.mode>=SceneModes+materialCount || d.params.projection[3][2]>=-.25f)continue;
        auto m=materialStates[d.mode-SceneModes];
        if(m.write && m.depth && !m.blend){receiver=d;break;}
    }
    if(!receiver.count)return 12;
    receiver.mesh=0;receiver.firstIndex=receiver.first=0;receiver.vertexCount=receiver.count=3;
    f.vertices.assign(3,{});f.indices.assign(3,0);f.draws.clear();
    auto& p=receiver.params.projection;
    std::memset(p,0,sizeof p);
    p[1][0]=p[0][1]=p[3][2]=-1;
    p[2][2]=1;p[2][3]=5;
    U pixel=U(f.pixels.size());f.pixels.push_back(~0u);
    auto strip=[&](float l,float r,float depth,float tint){
        Draw d{};
        d.first=U(f.vertices.size());d.count=6;d.params.flags=2;
        d.uiState=0; // Opaque, depth test and depth write.
        d.params.texel=pixel;d.params.width=d.params.height=1;
        std::memcpy(d.params.projection,p,sizeof p);
        for(int k=0;k<3;++k)d.params.model[k][k]=1;
        for(unsigned k:{0,1,2,1,3,2}){
            auto& v=f.vertices.emplace_back();
            v.position[0]=((k&1?r:l)/200-1)*depth;
            v.position[1]=(k&2?1.f:-1.f)*depth;v.position[2]=-depth;
            v.color[0]=v.color[1]=v.color[2]=tint;v.color[3]=1;
        }
        f.draws.push_back(d);
    };
    for(int x=10;x<390;x+=20)strip(x,x+1+(x/20)%3,40,1);
    strip(0,400,46,.6f);
    f.draws.push_back(receiver);
    if(!device.render(f))return 4;
    U tested=0,failures=0,dark=0;
    auto rgb=device.pixels();
    for(int y=10;y<230;++y)for(int x=10;x<390;++x){
        int r=rgb[4*(400*y+x)];
        if((x-10)%20<1+((x-10)/20)%3){
            ++tested;failures+=r<254;
        }else if(r<151)++dark;
    }
    printf("Thin strips failures %u/%u, shaded background %u\n",failures,tested,dark);
    // A disabled AO pass cannot satisfy the positive control.
    return failures || ((device.features&Device::Ambient) && !dark)?15:0;
}

#ifdef TERMINA_SESSION
// Bypass Presentation on purpose. A lower or alternate-eye draw must not
// affect a single readback pixel, even if the producer handed us both.
static int checkSingleScreen(Device& device){
    static_assert(Device::view==Device::View::Game);
    Frame f;
    auto marker=[&](U screen,U channel){
        auto& d=f.draws.emplace_back();
        d.screen=screen;d.params.flags=2;
        d.first=U(f.vertices.size());d.count=3;
        for(int i=0;i<4;++i)d.params.projection[i][i]=1;
        for(int i=0;i<3;++i)d.params.model[i][i]=1;
        for(int i=0;i<3;++i){
            auto& v=f.vertices.emplace_back();
            v.position[0]=i==0?1:-1;v.position[1]=i==1?1:-1;
            v.color[channel]=v.color[3]=1;
        }
    };
    auto read=[&](bool generated){
        if(!device.render(f,generated))throw std::runtime_error("readback failed");
        return std::vector<unsigned char>(device.pixels(),device.pixels()+device.readbackBytes());
    };
    marker(0,0);
    auto red=read(false);
    unsigned visible=0;
    for(size_t i=0;i<red.size();i+=4)visible+=red[i]>200 && red[i+1]<20 && red[i+2]<20;
    if(visible<100)return 31;
    f.draws[0].screen=1;
    auto blank=read(false);
    if(blank==red)return 32;
    marker(2,0);
    if(read(true)!=blank)return 33;
    marker(0,1);
    const auto markerDraw=f.draws.back();
    f.draws={markerDraw};
    auto green=read(false);
    if(green==blank || green==red)return 34;
    marker(1,0);marker(2,0);
    for(int i=0;i<4;++i){
        if(i==2)device.requestTrim();
        if(read(i%2)!=green)return 35;
        std::reverse(f.draws.begin(),f.draws.end());
    }
    printf("PASS single-screen Vulkan readback, positive control %u pixels, %u bytes unchanged on mixed original/generated frames\n",visible,device.readbackBytes());
    return 0;
}
#endif
int main(int argc,char** argv){
    Prepared prepared;
    if(argc<2 || !prepared.open())return 1;
    Device device;
    device.testWindMs=0;
    if(auto path=getenv("MM_CACHE_PATH"))device.pipelineStore.path=path;
#ifndef TERMINA_SESSION
    if(getenv("MM_TOP_ONLY"))device.view=Device::View::Game;
#endif
    if(const char* window=getenv("MM_WINDOW")){
        U width,height;
        std::istringstream in(window);
        if(!(in>>width>>height) || !(in>>std::ws).eof() || getenv("MM_CHECK_MOTION") ||
           !device.readbackSize(width,height))return 12;
#ifndef TERMINA_SESSION
        device.view=Device::View::Game;
#endif
        device.expand=getenv("MM_EXPAND")!=nullptr;
    }
    device.features=getenv("MM_NO_POST")?0:Device::Bloom;
    // Exercise the same settings conversion as the Android render session.
    if(const char* config=getenv("MM_PICTURE")){
        std::istringstream in(config);
        int effects,scale,level,v[8];
        if(!(in>>effects>>scale>>level) || effects<0 || (U(effects)&~(31u|Device::Mist)))return 12;
        for(auto& value:v)if(!(in>>value))return 12;
        if(!(in>>std::ws).eof())return 12;
        device.picture=Device::Picture::fromControls(v);
        device.features=device.picture.enabled(effects);
        device.resolution=std::clamp(scale,1,6);
        device.shadowSize=Device::Picture::shadowPixels(level);
        std::cout<<"Picture features="<<device.features<<" scale="<<device.resolution
                 <<" shadow="<<device.shadowSize<<std::endl;
    }
    if(!device.init(nullptr,getenv("MM_ATLAS")?UINT32_MAX:0,(device.features&(15|Device::Mist))!=0 || device.resolution!=0))return 2;
    device.bindPack(prepared.assets);
    if(getenv("MM_PREWARM")){
        const auto begin=std::chrono::steady_clock::now();
        const U goal=getenv("MM_WARM_LIMIT") ? std::min(device.warmTotal,U(atoi(getenv("MM_WARM_LIMIT")))):device.warmTotal;
        // Test distinct slices on memory-constrained software Vulkan.
        // A partial set must never be used to render a frame.
        const bool slice=argc==2 && std::string_view(argv[1])=="--warm-only";
        if(slice && getenv("MM_WARM_START")){
            device.warmDone=U(atoi(getenv("MM_WARM_START")));
            if(device.warmDone>=goal)return 63;
            std::cout<<"From "<<device.warmDone<<std::endl;
        }
        while(device.warmDone<goal){
            if(!device.warmStep(1))return 61;
            if(device.warmDone%100==0)std::cout<<"Warmed "<<device.warmDone<<std::endl;
        }
        if(device.warmDone!=goal || (goal==device.warmTotal && !device.warmStep(1)))return 62;
        const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now()-begin).count();
        std::cout<<"Warmed "<<device.warmDone<<" cached bytes "<<device.loadedBytes
                 <<" saved "<<device.savePipelines()<<" host ms "<<ms<<std::endl;
        if(slice)return 0;
    }
    struct Report {
        Device& device;
        ~Report(){std::cout<<"On-demand pipeline batches "<<device.runtimeMisses<<std::endl;}
    } report{device};
#ifdef TERMINA_SESSION
    if(argc==2 && std::string_view(argv[1])=="--screen-test")return checkSingleScreen(device);
#endif
    // Pair MM_FIELD_FIXTURE=1 at frame 665 with this opt-in host
    // benchmark. Compare the same camera and weather with and without
    // the Mist bit in MM_PICTURE. Exclude pipeline creation and uploads.
    if(getenv("MM_FIELD_BENCH")){
        Frame f;
        if(argc!=2 || !load(f,argv[1]))return 13;
        std::ifstream meta(std::string(argv[1])+".mist");
        auto& feet=f.mist;
        U clock;
        if(!(meta>>feet.scene>>feet.actor>>feet.x>>feet.y>>feet.z>>clock) ||
           feet.scene!=0x2d || !feet.actor)return 14;
        feet.environment(feet.scene,clock,false,false);
        constexpr int warm=10;
        std::array<long long,21> times{};
        for(int i=-warm;i<int(times.size());++i){
            feet.seconds=float(i+warm)/30.f;
            const auto start=std::chrono::steady_clock::now();
            if(!device.render(f))return 4;
            if(i>=0)times[i]=std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now()-start).count();
        }
        std::sort(times.begin(),times.end());
        std::cout<<"Termina Field median us "<<times[times.size()/2]<<" roots "
                 <<device.visibleRoots()<<" fog tiles "<<device.mistCells[0]<<std::endl;
        if((device.features&Device::Mist) && (!(device.mistTrace&(1u<<27)) ||
            !device.mistCells[0] || device.mistCells[3]))return 15;
        return 0;
    }
    if(getenv("MM_CHECK_POSTS"))return checkPosts(device,argv[1]);
    if(getenv("MM_CHECK_LAYERS")){
        for(int i=1;i<argc;++i)if(int rc=checkLayers(device,argv[i]))return rc;
        return 0;
    }
    // Isolated, non-consecutive gameplay checkpoints. Keep compiled pipelines
    // resident, but never carry a previous branch's feedback into a new one.
    if(argc==2 && std::string(argv[1])=="--steps"){
        std::string path;
        while(std::getline(std::cin,path)){
            if(path.empty())continue;
            if(int error=replay(device,{path}))return error;
        }
        return std::cin.eof()?0:1;
    }
    return replay(device,std::vector<std::string>(argv+1,argv+argc));
}

static int replay(Device& device,const std::vector<std::string>& captures){
    Frame frame;
    std::vector<Wide> digests(captures.size());
    // A diagnostic control pass removes only the quads that sample the
    // previous display. Replaying a sparse sequence would measure a blend
    // with the wrong image, so require an unbroken range in this mode.
    const bool motion=getenv("MM_CHECK_MOTION")!=nullptr;
    const bool checkRate=getenv("MM_CHECK_120HZ")!=nullptr;
    const bool poses=getenv("MM_CHECK_POSES")!=nullptr;
    Interpolator interpolation;
    MmOverlay::Layout layout;
    const auto* overlay=getenv("MM_OVERLAY");
    if(overlay){
        if(!strcmp(overlay,"touch"))layout.touch=true;
        else if(strcmp(overlay,"pad"))return 3;
        if(const char* points=getenv("MM_FACE")){
            std::istringstream in(points);
            for(auto& p:layout.face)if(!(in>>p.x>>p.y>>p.size))return 12;
            if(!(in>>std::ws).eof() || !layout.valid())return 12;
        }
        if(const char* controls=getenv("MM_MAP")){
            std::istringstream in(controls);
            int size,opacity;
            if(!(in>>size>>opacity) || !(in>>std::ws).eof())return 12;
            layout.setMap(size,opacity);
        }
    }
    Frame previous;
    unsigned pairs=0;
    unsigned changed=0;
    if(motion || poses){
        U previous=0;
        for(const auto& path:captures){
            auto file=std::filesystem::path(path).filename().string();
            U number=0;
            if(sscanf(file.c_str(),"frame-%u",&number)!=1 || !number ||
               file!="frame-"+std::to_string(number)+".bin" || (previous && number!=previous+1)){
                std::cerr<<"Expected consecutive frames at "<<path<<std::endl;return 7;
            }
            previous=number;
        }
    }
    for(int pass=0;pass<(motion?3:2);++pass){
      device.resetFeedback();
      for(size_t i=0;i<captures.size();++i){
        const auto& name=captures[i];
        if(poses && i)std::swap(frame,previous);
        if(!load(frame,name)){std::cerr<<"Invalid frame "<<name<<std::endl;return 3;}
        if(std::ifstream(name+".upper")){
            if(std::any_of(frame.draws.begin(),frame.draws.end(),[](auto& d){return d.screen!=0;}))return 17;
        }else if(overlay){
            MmOverlay::importViews(frame);
            const auto stats=MmOverlay::compose(frame,layout);
            if(!pass)printf("HUD %s map=%u status=%u items=%u prompts=%u panel=%u gameplay=%u\n",name.c_str(),
                            stats.map,stats.status,stats.items,stats.prompts,U(stats.panel),U(stats.gameplay));
        }
#ifdef MM_DEK_TEXT
        if(auto* root=getenv("MM_INVENTORY_SHEETS");root && InventorySkin::supported(frame.dekPage)){
            static InventorySkin art{DekText::mapTitle};
            const bool gift=InventorySkin::offering(frame.dekPage);
            if(!gift && !art.pages[InventorySkin::sheetIndex(frame.dekPage)]){
                std::vector<int32_t> pixels(InventorySkin::width*InventorySkin::height);
                std::ifstream file(std::string(root)+"/sheet"+std::to_string(InventorySkin::book(frame.dekPage)?Frame::Notebook:frame.dekPage)+".bin",std::ios::binary);
                if(!file.read(reinterpret_cast<char*>(pixels.data()),pixels.size()*4))return 19;
                art.install(frame.dekPage,pixels);
            }
            int day=0,minute=0;
            if(!gift && !(std::ifstream(name+".clock")>>day>>minute))return 20;
            if(!art.apply(frame,day,minute))return 20;
        }
        static DekText text;
        if(auto v=getenv("MM_HD"))text.scale=atoi(v);
        printf("HD batches=%u ",text.apply(frame));
#endif
        printf("Render %s meshes=%zu draws=%zu UI=%zu\n",name.c_str(),frame.meshes.size(),frame.draws.size(),frame.vertices.size());
        fflush(stdout);
        if(getenv("MM_FORCE_GLOW"))frame.glowRequested=true;
        size_t removed=0;
        if(pass==2){
            removed=std::erase_if(frame.draws,[&](const Draw& d){return frame.samplesHistory(d);});
        }
        // Retain the same immutable terrain in both passes so cache lifetime
        // is independent of whether interpolated samples were requested.
        if(poses && i)restoreMeshes(previous,frame);
        if(poses && pass==1 && i){
            if(interpolation.prepare(previous,frame)){
                ++pairs;
                for(float phase:{.25f,.5f,.75f}){
                    if(!device.render(interpolation.at(phase),true))return 4;
                    if(phase==.5f && getenv("MM_SAVE_MIDPOINT")){
                        std::ofstream output(name+".mid",std::ios::binary);
                        output.write(reinterpret_cast<const char*>(device.pixels()),device.readbackBytes());
                        output.close();if(!output)return 5;
                    }
                }
            }
        }else if(checkRate && pass==1 && i)
            for(int extra=0;extra<3;++extra)if(!device.render(frame,true))return 4;
        if(!device.render(frame))return 4;
        if(getenv("MM_QUERY_TEST") && i){
            if(!device.gpuMicros)return 18;
            std::cout<<"GPU us "<<device.gpuMicros<<'\n';
        }
        if((device.features&Device::Grass) && (!pass || poses))
            std::cout<<"Grass "<<std::filesystem::path(name).filename().string()
                     <<" roots="<<device.visibleRoots()<<'\n';
        const U bytes=device.readbackBytes();
        auto* pixels=device.pixels();
        const auto digest=hashMaterial(14695981039346656037ull,pixels,bytes);
        if(pass==2){
            std::vector<unsigned char> reference(bytes);
            std::ifstream original(name+".rgba",std::ios::binary);
            if(!original.read(reinterpret_cast<char*>(reference.data()),bytes))return 5;
            auto* control=reinterpret_cast<const unsigned char*>(pixels);
            if(memcmp(control+bytes/2,reference.data()+bytes/2,bytes/2))return 8;
            U delta=0,significant=0;
            for(U k=0;k<bytes/2;k+=4){
                const int diff=std::max({abs(int(reference[k])-control[k]),
                    abs(int(reference[k+1])-control[k+1]),abs(int(reference[k+2])-control[k+2])});
                delta+=diff>0;significant+=diff>=8;
            }
            if(delta && !removed)return 9;
            if(significant)++changed;
            printf("Motion %s history=%zu changed=%u significant=%u\n",name.c_str(),removed,delta,significant);
            if(removed && getenv("MM_SAVE_CONTROL")){
                std::ofstream out(name+".control",std::ios::binary);
                out.write(reinterpret_cast<const char*>(control),bytes/2);
                out.close();if(!out)return 5;
            }
            continue;
        }
        if(pass){
            if(digests[i]!=digest){
                if(getenv("MM_SAVE_MISMATCH")){
                    std::ofstream out(name+".mismatch",std::ios::binary);
                    out.write(reinterpret_cast<const char*>(pixels),bytes);
                }
                std::cerr<<"Mismatch "<<name<<std::endl;
                return 6;
            }
            printf("Verified repeat %016llx\n",(unsigned long long)digest);fflush(stdout);
            continue;
        }
        digests[i]=digest;
        std::ofstream out(name+".rgba",std::ios::binary);
        out.write(reinterpret_cast<const char*>(pixels),bytes);
        out.close();if(!out)return 5;
      }
    }
    if(motion && !changed){std::cerr<<"No measurable history contribution\n";return 10;}
    if(poses){
        std::cout<<"Interpolated pairs "<<pairs<<"/"<<captures.size()-1<<std::endl;
        if(!pairs)return 11;
    }
    return 0;
}
