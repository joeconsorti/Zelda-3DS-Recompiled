// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm_native.hpp"
#include "mm_file_fx.hpp"
#include <set>
namespace saria::port {
// Offline only. The ARM64 runner and Vulkan driver can live on different
// hosts. This test transfers a native Frame, never a 3DS command stream.
struct RenderCheck : MmNative {
    FileFx fileFx;
    std::set<U> requested;
    U captures{};
    Assets sidecar{};
    ~RenderCheck(){scene.stream.reset();if(sidecar.data)munmap(const_cast<unsigned char*>(sidecar.data),sidecar.bytes);}
    bool open(Platform& p,const char* path=getenv("MM_SCENE"),bool live=false){
        if(!path)return true;
        int fd=::open(path,O_RDONLY);
        if(fd<0)return false;
        struct stat info{};
        if(fstat(fd,&info) || info.st_size<32){close(fd);return false;}
        auto* data=mmap(nullptr,info.st_size,PROT_READ,MAP_PRIVATE,fd,0);
        close(fd);
        if(data==MAP_FAILED)return false;
        sidecar={static_cast<const unsigned char*>(data),0,Wide(info.st_size)};
        if(!scene.open(p.assets,sidecar))return false;
        if(const char* list=live?nullptr:getenv("MM_FRAMES")){
            while(*list){
                char *end=nullptr;
                U value=strtoul(list,&end,10);
                if(!value || (*end && *end!=','))return false;
                requested.insert(value);list=*end?end+1:end;
            }
        }
        scene.begin(p.frame);return true;
    }
    bool observe(Platform& p,const Context& c,U pc,U number){
        if(!sidecar.data)return true;
        auto& f=p.frame;
        auto r=c.r;const char* error=nullptr;
        if(pc==0x140e10 && r[14]==0x5e9488){
            if(scene.submit(p.ram,f,r[7],r[10],r[5],p.uniforms))++meshes;
            else error=scene.failure;
        }else if(pc==0x1259b4 && r[14]==0x5e5d4c){
            float u[96][4];memcpy(u,p.uniforms,sizeof(u));
            if(r[2]!=3 || !p.ram.at(r[1],48))return false;
            memcpy(u+20,p.ram.at(r[1],48),48);
            if(ui.submit(p.ram,f,r[4],u))++interfaces;
            else error=ui.failure;
        }
        if(error){
            if(++failed<=16)fprintf(stderr,"Rendering %u pc=%x lr=%x object=%x: %s\n",number,pc,r[14],r[4],error);
            return false;
        }
        return true;
    }
    bool present(Platform& p,U n,bool live=false){
        if(!sidecar.data)return true;
        auto& frame=p.frame;
        frame.upperClear=upperClear(p.ram);
        post.finish();
        if(p.routed!=frame.draws.size())return false;
        if(requested.contains(n)){
            // Diagnostic only. The frame contains the image decoded during
            // DrawUi. Compare it to the same address after queued uploads,
            // without changing the submitted image or the game memory.
            if(getenv("MM_CHECK_UPLOADS")){
                std::vector<U> after;
                for(const auto& e:frame.images){
                    U bytes=textureBytes(e.width,e.height,e.format);
                    if(!bytes || e.compiledKey || Wide(e.offset)+e.width*e.height>frame.pixels.size())continue;
                    const auto* src=p.ram.at(e.source,bytes);
                    if(!src)continue;
                    after.resize(e.width*e.height);
                    expandPixels(src,e.width,e.height,e.format,reinterpret_cast<unsigned char*>(after.data()));
                    if(!memcmp(after.data(),frame.pixels.data()+e.offset,after.size()*sizeof(U)))continue;
                    unsigned overlaps=0;
                    for(const auto& cp:p.copies)
                        if(cp.bytes && Wide(cp.destination)<Wide(e.source)+bytes &&
                           Wide(e.source)<Wide(cp.destination)+cp.bytes)++overlaps;
                    printf("Image changed frame=%u offset=%x source=%x format=%x width=%u height=%u uploads=%u\n",
                           n,e.offset,e.source,e.format,e.width,e.height,overlaps);
                }
            }
        }
        if(!ui.finishUploads(p.ram,frame,p.copies))return fail(ui.failure);
        fileFx.append(frame,n);
        if(requested.contains(n)){
            std::ofstream out("frame-"+std::to_string(n)+".bin",std::ios::binary);
            auto write=[&](auto& v){
                U count=v.size();out.write(reinterpret_cast<char*>(&count),4);
                if(count)out.write(reinterpret_cast<const char*>(v.data()),count*sizeof(v[0]));
            };
            out.write("MMFRAME2",8);
            U effects=frame.upperClear|U(frame.glowRequested);
            out.write(reinterpret_cast<char*>(&effects),4);
            write(frame.draws);write(frame.pixels);write(frame.vertices);write(frame.indices);
            U count=frame.meshes.size();out.write(reinterpret_cast<char*>(&count),4);
            for(auto& g:frame.meshes){write(g->vertices);write(g->indices);}
            out.close();if(!out)return false;
            ++captures;
            printf("Vulkan input %u draws=%zu meshes=%zu UI vertices=%zu\n",n,frame.draws.size(),frame.meshes.size(),frame.vertices.size());
        }
        // Hand off the complete frame before scene.begin recycles storage.
        if(live && (!p.present || !p.present(p,frame)))return fail("presentation stopped");
        ui.fog.last=0;scene.begin(frame);p.routed=0;return true;
    }
};
}
