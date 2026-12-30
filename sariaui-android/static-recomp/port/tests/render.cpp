// SPDX-License-Identifier: GPL-2.0-or-later
#include "../render/device.hpp"
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include <string_view>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>
using namespace saria;
using namespace saria::port;
// Reconstruct the old contiguous upload independently of GPU cache offsets.
static Frame flattened(const Frame& source){
    Frame result=source;
    std::vector<std::pair<U,U>> offsets;
    for(const auto& g:source.meshes){
        offsets.emplace_back(result.vertices.size(),result.indices.size());
        result.vertices.insert(result.vertices.end(),g->vertices.begin(),g->vertices.end());
        result.indices.insert(result.indices.end(),g->indices.begin(),g->indices.end());
    }
    for(auto& d:result.draws)if(d.mesh){
        auto [v,i]=offsets.at(d.mesh-1);
        d.first+=v;
        d.firstIndex+=i;
        d.mesh=0;
    }
    result.meshes.clear();
    result.sharedVertices=result.sharedIndices=0;
    return result;
}
// Change only the texture path. The storage sampler performs floating
// point interpolation, while hardware uses device-specific subtexel bits.
static Frame buffered(const Frame& source){
    Frame result=source;
    std::vector<U> words;
    for(const auto& image:source.atlases){
        words.push_back(U(result.pixels.size()));
        result.pixels.insert(result.pixels.end(),image->begin(),image->end());
    }
    auto flatten=[&](U& image){
        if(image&atlasTexture)image=words.at(image&~atlasTexture);
    };
    for(auto& draw:result.draws){
        flatten(draw.params.texel);
        const U flags=draw.params.flags;
        if(U offset=uiOffset(flags))flatten(result.pixels[offset]);
        if(flags&materialFlag)for(U slot=1;slot<3;++slot)
            flatten(result.pixels[materialAt(flags)+layerStart+slot*layerWords]);
    }
    result.atlases.clear();
    result.atlasWords=0;
    return result;
}
// Give every triangle corner a separate vertex. This provides a reference
// image for indexed draws with a nonzero base vertex and shared corners.
static Frame expanded(const Frame& source){
    Frame result=source;
    result.vertices.clear();
    result.indices.clear();
    for(auto& draw:result.draws){
        const U start=draw.first;
        draw.first=U(result.vertices.size());
        if(draw.params.flags&1){
            // Different draws may share the same source index span.
            // Each expanded draw needs its own sequential output indices.
            const U offset=draw.firstIndex;
            draw.firstIndex=U(result.indices.size());
            draw.vertexCount=draw.count;
            assert(draw.count<=65536);
            for(U j=0;j<draw.count;++j){
                const auto i=source.indices.at(offset+j);
                result.vertices.push_back(source.vertices.at(start+i));
                result.indices.push_back(uint16_t(j));
            }
        }else{
            result.vertices.insert(result.vertices.end(),source.vertices.begin()+start,
                                   source.vertices.begin()+start+draw.count);
        }
    }
    return result;
}

static void vertexLighting(Device& gpu){
    Frame f;
    f.draws.resize(1);
    auto& d=f.draws.front();
    // Draw on the lower viewport to measure color before post processing.
    d.screen=1;d.mode=Overlay;d.vertexCount=4;d.count=6;
    d.params.projection[0][1]=d.params.projection[1][0]=-1;
    d.params.projection[3][3]=1;
    for(int i=0;i<3;++i)d.params.model[i][i]=1;
    f.indices={0,1,2,1,3,2};
    for(int i=0;i<4;++i){
        Vertex v{};
        v.position[0]=(i&2)?1:-1;
        v.position[1]=(i&1)?1:-1;
        v.color[0]=v.color[1]=v.color[2]=.5f;
        v.color[3]=1;
        v.normal[2]=127;v.weights[0]=255;
        f.vertices.push_back(v);
    }
    const float data[][4]={
        {1,1,1,1},{1,1,1,1},
        {0,0,-1,1},{.5f,0,0,1},{0,.25f,0,0},
        {0,0,-1,0},{1,1,1,1},{1,1,1,1},
        {0,0,1,1},{1,0,0,1},{0,0,.125f,0},
        {1,0,0,0},{0,1,0,0},{0,0,-1,0}
    };
    f.pixels.resize(sizeof(data)/4);
    std::memcpy(f.pixels.data(),data,sizeof(data));
    d.params.flags=1|litFlag|rigidLightFlag|((lightWords+1)<<2);
    auto check=[&](int r,int g,int b){
        assert(gpu.render(f));
        auto p=gpu.pixels()+4*(400*360+200);
        assert(std::abs(int(p[0])-r)<=1 && std::abs(int(p[1])-g)<=1 && std::abs(int(p[2])-b)<=1);
    };
    check(128,64,32);
    d.params.flags|=colorFlag;
    check(64,32,16);
    d.params.flags&=~rigidLightFlag;
    d.bones=1;
    check(128,32,16);
    f.pixels.pop_back();
    assert(!gpu.render(f));
    d.params.flags=1|litFlag|rigidLightFlag|(lightWords<<2);
    d.bones=0;
    assert(!gpu.render(f));
    std::puts("Verified rigid, tinted and skinned lighting with disabled and back-facing lights");
}

static void mirroredSprite(Device& gpu){
    // A quarter texture must form one centered effect, not four copies.
    Frame f;
    Draw d{};
    d.count=4;
    d.params.width=d.params.height=8;
    d.params.projection[0][1]=d.params.projection[1][0]=-1;
    d.params.projection[3][3]=1;
    for(int i=0;i<3;++i)d.params.model[i][i]=1;
    for(int i=0;i<4;++i){
        Vertex v{};
        v.position[0]=(i&2)?1:-1;
        v.position[1]=(i&1)?1:-1;
        for(auto& channel:v.color)channel=1;
        v.uv[0]=1+v.position[0];v.uv[1]=1-v.position[1];
        f.vertices.push_back(v);
    }
    f.pixels.assign(64,0xff000000);
    for(U y=0;y<4;++y)for(U x=4;x<8;++x)f.pixels[y*8+x]=0xffffffff;
    auto lit=[&](U x,U y){return gpu.pixels()[4*(400*y+x)]>128;};
    d.sampling=samplerWrap(3,3);
    f.draws.push_back(d);
    assert(gpu.render(f));
    for(U x:{150,250})for(U y:{90,150})assert(lit(x,y));
    for(U x:{50,350})for(U y:{30,210})assert(!lit(x,y));
    f.draws[0].sampling=samplerWrap(2,3);
    assert(gpu.render(f));
    assert(lit(150,90) && !lit(250,90) && lit(350,150));
    // Sample the same checkerboard from the GPU image and a transient
    // buffer. Include all edges and both negative and positive UVs.
    const U pixels[]={0xff0000ff,0xff00ff00,0xffff0000,0xffffffff};
    gpu.bindPack({reinterpret_cast<const unsigned char*>(pixels),0,sizeof(pixels)});
    auto& draw=f.draws[0];
    draw.params.width=draw.params.height=2;
    f.pixels.assign(pixels,pixels+4);
    for(auto& v:f.vertices){v.uv[0]-=.5f;v.uv[1]-=.5f;}
    for(U wrap:{0u,5u,10u,8u,2u}){
        draw.sampling=linearFilter|(wrap<<8);
        draw.params.texel=preparedTexture;
        const auto before=gpu.sampledBytes();
        assert(gpu.render(f) && gpu.sampledBytes()==before+64);
        std::vector<unsigned char> actual(gpu.pixels(),gpu.pixels()+400*240*4);
        assert(gpu.render(f) && gpu.sampledBytes()==before+64);
        draw.params.texel=0;
        assert(gpu.render(f));
        for(size_t i=0;i<actual.size();++i)
            assert(std::abs(int(actual[i])-int(gpu.pixels()[i]))<=2);
    }
    gpu.bindPack({});
    std::puts("Vulkan filtering matched the independent buffer sampler at all checkerboard pixels");
    // Two bordered 1024-square images cannot fit side by side or one
    // above the other. Force storage, then let a sampled frame overwrite
    // part of that storage with dark pixels before reusing the same images.
    gpu.requestTrim();
    Frame large;
    large.vertices=f.vertices;
    d.params.width=d.params.height=1024;
    for(U color:{0xff0000ffu,0xffffffffu}){
        assert(large.attach(std::make_shared<Atlas>(1024*1024,color),d.params));
        large.draws.push_back(d);
    }
    assert(gpu.render(large) && lit(200,120));
    const auto uploaded=gpu.imageBytes();
    assert(gpu.render(large) && gpu.imageBytes()==uploaded);
    Frame small;
    small.vertices=f.vertices;
    small.pixels.assign(1536*1024,0xff000000);
    d.params.width=d.params.height=8;
    assert(small.attach(std::make_shared<Atlas>(64,0xff000000),d.params));
    small.draws.push_back(d);
    const auto sampled=gpu.sampledBytes();
    assert(gpu.render(small) && !lit(200,120) && gpu.sampledBytes()>sampled);
    const auto afterSmall=gpu.imageBytes();
    assert(afterSmall==uploaded+10*10*4);
    assert(gpu.render(large) && lit(200,120));
    if(gpu.arenaBytes()==32*1024*1024)assert(gpu.imageBytes()==afterSmall+8*1024*1024);
    std::puts("Cached glyph storage restored after overlapping sampled-only frame");
}

// Check broad UI regions instead of pinning image hashes to a driver,
// one particle position or one instant of the heart animation.
static void checkForestUI(std::string_view capture,const unsigned char* pixels){
    auto region=[&](unsigned x,unsigned y,unsigned w,unsigned h,auto predicate){
        unsigned total=0;
        for(unsigned row=y;row<y+h;++row)for(unsigned col=x;col<x+w;++col){
            const auto* p=pixels+4*(400*row+col);
            total+=predicate(p[0],p[1],p[2]);
        }
        return total;
    };
    if(capture.ends_with("6220") || capture.ends_with("6250")){
        // The two buttons are red and blue on the save confirmation screen.
        assert(region(85,350,100,26,[](int r,int,int b){return r>b+30 && r>100;})>750);
        assert(region(195,350,120,26,[](int r,int,int b){return b>r+30 && b>100;})>1200);
    }
    if(capture.ends_with("6150") || capture.ends_with("6300") || capture.ends_with("6500")){
        // The live HUD must return after the menu and stay visible during movement.
        assert(region(119,242,55,17,[](int r,int g,int b){return r>170 && g<90 && b<90;})>75);
    }
    if(capture=="return600"){
        // A loaded forest save restarts inside the house. Check hearts, the
        // parchment map and the green tunic above it on the upper display.
        assert(region(119,242,55,17,[](int r,int g,int b){return r>170 && g<90 && b<90;})>75);
        assert(region(108,290,186,150,[](int r,int g,int b){return r>180 && g>130 && b<170;})>8000);
        assert(region(125,60,140,160,[](int r,int g,int b){return g>r+15 && g>b+15;})>400);
    }
    if(capture=="return1000"){
        // On re-entry the camera looks at the bright opening in the curtain.
        assert(region(159,46,105,80,[](int r,int g,int b){return r>135 && g>120 && b<170;})>300);
        assert(region(119,242,55,17,[](int r,int g,int b){return r>170 && g<90 && b<90;})>75);
    }
    if(capture=="return800" || capture=="return1200"){
        // Forest area name over the scene and the cyan map by the ladder.
        assert(region(115,173,175,40,[](int r,int g,int b){return std::min({r,g,b})>120;})>250);
        assert(region(4,172,103,63,[](int r,int g,int b){return g>r+20 && b>r+20;})>750);
    }
    if(capture.ends_with("6800")){
        // White text over the dialogue box and a dimmed lower display.
        assert(region(40,165,320,64,[](int r,int g,int b){return std::min({r,g,b})>200;})>200);
        assert(region(116,280,125,104,[](int r,int g,int b){return r+g+b<240;})>9000);
    }
}

static void surfaceGeometry(){
    VkSurfaceCapabilitiesKHR caps{};
    caps.minImageExtent={64,64};
    caps.maxImageExtent={2560,1440};
    caps.currentExtent={1920,1080};
    caps.currentTransform=VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR;
    caps.supportedTransforms=caps.currentTransform|VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    VkSwapchainCreateInfoKHR sc{};
    assert(configureSwapchain(sc,caps,{}) && sc.imageExtent.width==1920 &&
           sc.imageExtent.height==1080 && sc.preTransform==VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR);
    caps.currentExtent={UINT32_MAX,UINT32_MAX};
    caps.supportedTransforms=caps.currentTransform;
    assert(!configureSwapchain(sc,caps,{}));
    assert(configureSwapchain(sc,caps,{3200,42}) && sc.imageExtent.width==2560 &&
           sc.imageExtent.height==64 && sc.preTransform==caps.currentTransform);
    caps.currentExtent={0,0};
    assert(!configureSwapchain(sc,caps,{1280,720}));
}

int main(int argc,char** argv){
    surfaceGeometry();
    assert(argc>2);
    auto fd=open(argv[1],O_RDONLY);
    struct stat st{};
    assert(fd>=0 && !fstat(fd,&st));
    void* mapping=mmap(nullptr,st.st_size,PROT_READ,MAP_PRIVATE,fd,0);
    close(fd);
    Assets assets;
    assert(mapping!=MAP_FAILED && saria_open_assets(&assets,mapping,st.st_size));
    {
        Device gpu,storageGpu;
        bool storageReady=false;
        unsigned emptyHearts=0;
        const auto* benchmark=std::getenv("SARIA_BENCH_EFFECTS");
        if(benchmark){
            char* end{};
            auto mask=std::strtoul(benchmark,&end,10);
            assert(end!=benchmark && !*end && mask<=31);
            gpu.view=Device::View::Game;
            gpu.features=U(mask);
            assert(gpu.init(nullptr,UINT32_MAX,(mask&15)!=0));
        }else assert(gpu.init());
        gpu.bindPack(assets);
        for(int i=2;i<argc;++i){
            Frame captured;
            auto* f=std::fopen(argv[i],"rb");
            assert(f);
            auto read=[&](auto& values){
                U n{};
                assert(std::fread(&n,4,1,f)==1 && n<4194304);
                values.resize(n);
                if(n)assert(std::fread(values.data(),sizeof(values[0]),n,f)==n);
            };
            U version{};
            assert(std::fread(&version,4,1,f)==1);
            const bool current=version==0x354d5246;
            const bool normals=current || version==0x344d5246;
            const bool atlases=normals || version==0x334d5246;
            const bool meshes=atlases || version==0x324d5246;
            if(current)read(captured.draws);
            else if(meshes){
                // FRM2 through FRM4 have no retained mip snapshot.
                U count{};
                assert(std::fread(&count,4,1,f)==1 && count<4194304);
                captured.draws.resize(count);
                for(auto& d:captured.draws)assert(std::fread(&d,offsetof(Draw,mipRecord),1,f)==1);
            }
            else{
                // Original captures start with the draw count, and lack mesh slots.
                assert(version<4194304);
                captured.draws.resize(version);
                for(auto& d:captured.draws)assert(std::fread(&d,offsetof(Draw,mesh),1,f)==1);
            }
            auto readVertices=[&](auto& vertices){
                if(normals)return read(vertices);
                // Captures up to FRM3 predate the packed normal attribute.
                U n{};
                assert(std::fread(&n,4,1,f)==1 && n<4194304);
                vertices.resize(n);
                for(auto& v:vertices)assert(std::fread(&v,offsetof(Vertex,normal),1,f)==1);
            };
            readVertices(captured.vertices);read(captured.indices);read(captured.pixels);
            assert(std::fread(captured.shadowStep,sizeof(float),4,f)==4);
            if(meshes){
                U count{};
                assert(std::fread(&count,4,1,f)==1 && count<=captured.draws.size());
                while(count--){
                    auto g=std::make_shared<Geometry>();
                    readVertices(g->vertices);read(g->indices);
                    captured.meshes.push_back(std::move(g));
                }
            }
            if(atlases){
                U count{};
                assert(std::fread(&count,4,1,f)==1 && count<=4096 && count<=3*captured.draws.size());
                while(count--){
                    auto image=std::make_shared<Atlas>();
                    read(*image);
                    captured.atlasWords+=image->size();
                    assert(captured.atlasWords<=ImageCache::capacity);
                    captured.atlases.push_back(std::move(image));
                }
            }
            assert(std::fgetc(f)==EOF);
            std::fclose(f);
            if(benchmark){
                // Reuse a complete capture so CPU compilation, decoding and file
                // I/O stay outside the sample. This measures static replay only.
                using Clock=std::chrono::steady_clock;
                for(int j=0;j<3;j++)assert(gpu.render(captured));
                std::array<double,15> times{};
                for(double& ms:times){
                    auto start=Clock::now();
                    assert(gpu.render(captured));
                    ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
                }
                std::sort(times.begin(),times.end());
                std::printf("FX=%u %s median %.2f p90 %.2f ms\n",gpu.features,argv[i],times[7],times[13]);
                continue;
            }
            auto frame=flattened(captured);
            auto lit=std::count_if(frame.draws.begin(),frame.draws.end(),
                [](const Draw& d){return (d.params.flags&litFlag)!=0;});
            if(lit)std::printf("%s: %zu vertex-lit draws\n",argv[i],size_t(lit));
            size_t linear=0;
            for(const auto& d:frame.draws){
                linear+=d.count;
                if(!(d.params.flags&1))continue;
                assert(size_t(d.firstIndex)+d.count<=frame.indices.size());
                for(U j=0;j<d.count;++j)assert(frame.indices[d.firstIndex+j]<d.vertexCount);
            }
            if(!frame.indices.empty())std::printf("%s: vertex and index bytes %zu vs %zu expanded\n",
                argv[i],frame.vertices.size()*sizeof(Vertex)+frame.indices.size()*2,linear*sizeof(Vertex));
            assert(gpu.render(captured));
            auto* pixels=gpu.pixels();
            auto bytes=gpu.uploadedBytes();
            assert(bytes>0);
            std::vector<unsigned char> first(pixels,pixels+400*480*4);
            auto geometry=gpu.geometryBytes();
            auto images=gpu.imageBytes();
            assert(gpu.render(captured) && gpu.uploadedBytes()==bytes);
            assert(gpu.geometryBytes()==geometry && gpu.imageBytes()==images);
            assert(!std::memcmp(pixels,first.data(),first.size()));
            if(!captured.meshes.empty() || !captured.atlases.empty()){
                if(!captured.meshes.empty())assert(geometry>0);
                if(!captured.atlases.empty())assert(images>0);
                std::printf("%s: %zu retained meshes, %zu transient geometry bytes on repeat\n",
                            argv[i],captured.meshes.size(),captured.vertices.size()*sizeof(Vertex)+captured.indices.size()*2);
                assert(gpu.render(frame) && gpu.uploadedBytes()==bytes);
                assert(!std::memcmp(pixels,first.data(),first.size()));
                if(!captured.atlases.empty()){
                    auto storage=buffered(frame);
                    assert(gpu.render(storage) && gpu.uploadedBytes()==bytes);
                    size_t changed=0;
                    int peak=0;
                    double squared=0;
                    for(size_t j=0;j<first.size();++j){
                        int delta=std::abs(int(first[j])-int(pixels[j]));
                        changed+=delta!=0;
                        peak=std::max(peak,delta);
                        squared+=delta*delta;
                    }
                    std::printf("%s sampled vs buffer: %zu changed channels, max %d, rms %.4f\n",
                                argv[i],changed,peak,std::sqrt(squared/first.size()));
                    // Keep the original exact check for cached vs contiguous
                    // UI images, independently of hardware filtering precision.
                    if(!storageReady){
                        assert(storageGpu.init(nullptr,0));
                        storageGpu.bindPack(assets);
                        storageReady=true;
                    }
                    assert(storageGpu.render(captured));
                    const auto* output=storageGpu.pixels();
                    std::vector<unsigned char> reference(output,output+first.size());
                    assert(storageGpu.render(storage));
                    assert(!std::memcmp(output,reference.data(),reference.size()));
                }
            }
            if(!frame.indices.empty()){
                auto reference=expanded(frame);
                assert(reference.vertices.size()==linear);
                assert(gpu.render(reference) && gpu.uploadedBytes()==bytes);
                assert(!std::memcmp(pixels,first.data(),first.size()));
            }
            unsigned count=0,minx=400,miny=480,maxx=0,maxy=0;
            for(unsigned p=0;p<400*480;++p){
                auto* color=pixels+p*4;
                if(!color[0]&&!color[1]&&!color[2])continue;
                ++count;
                minx=std::min(minx,p%400);miny=std::min(miny,p/400);
                maxx=std::max(maxx,p%400);maxy=std::max(maxy,p/400);
            }
            std::printf("%s: %u nonblack pixels, bounds %u,%u - %u,%u\n",argv[i],count,minx,miny,maxx,maxy);
            std::string_view capture=argv[i];
            capture.remove_prefix(capture.find_last_of('/')+1);
            checkForestUI(capture,pixels);
            if(normals && (capture=="return600" || capture=="return800" ||
                                       capture=="return1000" || capture=="return1200")){
                // A draw-count check catches missing CMB lighting bindings even
                // if the unlit scene still passes the HUD and text checks.
                assert(lit>0);
                assert(std::any_of(frame.draws.begin(),frame.draws.end(),
                    [](const Draw& d){return (d.params.flags&litFlag) && d.bones;}));
            }
            if(capture=="frame135" || capture=="reload135" || capture=="persist135"){
                unsigned red=0;
                for(unsigned y=291;y<305;++y)for(unsigned x=220;x<257;++x){
                    auto* p=pixels+(y*400+x)*4;
                    if(p[0]>160 && p[1]<80 && p[2]<80)++red;
                }
                if(capture=="frame135")emptyHearts=red;
                else assert(red>emptyHearts+25);
            }
            if(capture=="forest5771" || capture=="forest5841"){
                // Kokiri Forest, after the camera moves outside. Reused upload
                // memory once turned the foot shadows into camera-sized planes.
                unsigned feet=0;
                for(const auto& d:frame.draws){
                    if(d.screen || !(d.sampling&4096) || d.params.width!=32 ||
                       d.params.height!=64 || d.count!=3)continue;
                    assert(d.mode==Translucent && (d.params.texel&preparedTexture));
                    for(U j=0;j<3;++j){
                        const auto& v=frame.vertices[d.first+frame.indices[d.firstIndex+j]];
                        for(float x:v.position)assert(std::abs(x)<40);
                    }
                    ++feet;
                }
                assert(feet>=2 && count>100000);
            }
            if(capture=="frame0")assert(count>0 && minx>=352 && miny>=198 && maxx<384 && maxy<230);
            if(capture=="frame45" || capture=="frame135")assert(count>100000 && miny==0 && maxy==479);
        }
        std::printf("Filtered material transfers %llu bytes\n",(unsigned long long)gpu.sampledBytes());
        if(!benchmark){
            mirroredSprite(gpu);
            vertexLighting(gpu);
        }
        std::printf("Uploaded %llu static bytes, no uploads on repeated frames\n",
                    (unsigned long long)gpu.uploadedBytes());
    }
    munmap(mapping,st.st_size);
}
