// SPDX-License-Identifier: GPL-2.0-or-later
#include "platform.hpp"
#include "render/geometry.hpp"
#include "render/images.hpp"
#include "controls.hpp"
#include "tests/uploads.hpp"
#include "tests/banks.hpp"
#include "tests/audio_effects.hpp"
#include <cmath>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
using namespace saria;
namespace saria::port {extern Wide modelHits,modelRequests,textureHits,textureRequests,geometryHits;}
// Exercise the recompiled US music player after the isolated menu run.
// Its start function calls the sound archive through a virtual method.
static bool checkMusic(port::Platform& app){
    app.cancelled=false;
    auto call=[&](U function,U y,U z,U x=0){
        auto c=app.main;
        c.r[1]=y;c.r[2]=z;
        U value{};
        return app.callback(c,function,x,value);
    };
    auto measure=[&](int blocks){
        float pcm[3200],peak=0;
        for(int block=0;block<blocks;++block){
            app.audio.mixer.render(pcm,1600);
            for(auto sample:pcm){
                if(!std::isfinite(sample))return 0.f;
                peak=std::max(peak,std::abs(sample));
            }
        }
        return peak;
    };
    for(U preset=0;preset<4;++preset){
        const U prior=app.played;
        if(!call(0x36ec40,app.kokiri,0) || !call(0x356018,7,preset?preset:~0u) ||
           app.pendingMusic[0]!=int(preset))return false;
        app.updateMusic();
        if(app.played!=prior+1 || app.missingCues)return false;
        const float peak=measure(45);
        if(peak<=0)return false;
        std::printf("Compiled forest music entry %u peak %.4f\n",preset,peak);
    }
    for(U index:{1415u,1429u,1469u,1484u,1413u}){
        const U id=0x01000000|index;
        const bool field=id==app.fieldMusic;
        const U last=field?1:(app.selector(id)&15)-1;
        const U prior=app.played;
        if(!call(0x36ec40,id,0) || !call(0x356018,field?0:7,last) ||
           app.pendingMusic[0]!=int(last) || app.musicIds[0]!=id)return false;
        app.updateMusic();
        if(app.played!=prior+1 || app.missingCues)return false;
        if(field && (!call(0x356018,2,1) || app.fieldModes[0]!=1))return false;
        const float peak=measure(90);
        if(peak<=0)return false;
        std::printf("Compiled cue %u entry %u peak %.4f\n",index,last,peak);
    }
    // Use the controls seen in the opening scene, with the bird gate
    // explicitly enabled here to exercise it independently of weather.
    // A stopped score leaves an audible return in both effect buses.
    // Check for leaked players on dry output before testing bird controls.
    if(!app.audio.mixer.stopGroup(8) || !app.audio.mixer.setDelay(0,0,0) ||
       !app.audio.mixer.setReverb({}) || measure(1)!=0 ||
       !call(0x47d868,0,0,2) || !call(0x2d0190,2,11,2) ||
       !call(0x2d0190,3,48,2) || !call(0x2d0190,4,1,2) ||
       !call(0x2d0190,5,32,2) || !call(0x2d0190,1,1,2) ||
       !app.updateNature() || app.nature[2].layers!=2)return false;
    const float birds=measure(360);
    if(birds<=0 || !call(0x34bdb8,0,0) || measure(1)!=0)return false;
    std::printf("Compiled bird player peak %.4f, stop passed\n",birds);
    // Enter the pinned, recompiled routines used by button input and
    // song playback. Their program and note writes come in different orders.
    const U player=app.instrumentOwner, bend=0x54acd4,gain=0x54acd8;
    app.ram.put(bend,std::bit_cast<U>(1.f));
    app.ram.put(gain,std::bit_cast<U>(.7f));
    for(U program=0;program<6;++program){
        if((program%2==0 && !call(0x2cfd24,program,0,player)) ||
           !call(0x2cfd74,bend,gain,player) ||
           (program%2==1 && !call(0x2cfd24,program,0,player)) ||
           !call(0x2cfcf0,9,0,player) || !call(0x2cfe00,0,0,player) ||
           !app.updateInstrument() || measure(18)<=0 ||
           !call(0x2cfe00,20,0,player) || !app.updateInstrument() || measure(5)<=0 ||
           !call(0x48961c,0,0,app.ocarinaCue) || measure(1)!=0)return false;
    }
    std::puts("Compiled instrument controls and release passed for six programs");
    // The timer's game wrapper plays an effect and writes variable 6 on
    // the same source. The old SDK path never attached its handle.
    if(!call(0x478d94,app.timerCue,2) || !app.updateSources() || measure(30)<=0 ||
       !call(0x48961c,0,0,app.timerCue) || measure(1)!=0)return false;
    std::puts("Compiled timer start, control and release passed");
    return true;
}
int main(int argc,char** argv) {
    setlinebuf(stdout);
    port::Platform app;
    if(!app.initialize())return 2;
    if(argc==2 && !std::strcmp(argv[1],"--verify-uploads")){
        port::checkUploads(app);
        return 0;
    }
    const bool banks=argc==3 && !std::strcmp(argv[2],"--verify-banks");
    if(argc==3 && !banks && !app.saves.openDirectory(argv[2]))return 2;
    void* data=nullptr;
    if(argc>=2) {
        int fd=open(argv[1],O_RDONLY);
        struct stat st{};
        if(fd<0 || fstat(fd,&st)!=0 || st.st_size<=0)return 2;
        data=mmap(nullptr,st.st_size,PROT_READ,MAP_PRIVATE,fd,0);
        close(fd);
        if(data==MAP_FAILED || !saria_open_assets(&app.assets,data,st.st_size))return 2;
    }
    if(banks){
        port::checkBanks(app);
        port::checkRoom(app);
        port::checkDelay(app);
        port::checkModulation(app);
        port::checkSpatial(app);
        munmap(data,app.assets.bytes);
        return 0;
    }
    // Host verification only. The Android library excludes this file.
    struct Run {
        U audible{},requested{};
        port::GeometryCache geometry;
        port::ImageCache images;
        Wide atlasBytes{},atlasWrites{};
        Wide scene{},uploaded{},transient{};
        const char* capture=getenv("SARIA_CAPTURE");
        const char* route=getenv("SARIA_ROUTE");
    } run;
    if(auto* value=getenv("SARIA_FRAMES"))run.requested=std::strtoul(value,nullptr,10);
    app.owner=&run;
    app.present=[](port::Platform& p,const port::Frame& frame){
        auto& test=*static_cast<Run*>(p.owner);
        U i=p.submitted;
        // Exercise the same placement policy as Vulkan on every frame,
        // including frames with moving poses between image captures.
        test.transient+=frame.vertices.size()*sizeof(port::Vertex)+frame.indices.size()*2;
        test.scene+=frame.sharedVertices*sizeof(port::Vertex)+frame.sharedIndices*2;
        if(!test.geometry.place(frame,[&](const port::Geometry& g,port::GeometryCache::Base){
            test.uploaded+=g.vertices.size()*sizeof(port::Vertex)+g.indices.size()*2;
        }))return false;
        test.atlasBytes+=frame.atlasWords*4;
        if(!test.images.place(frame,[&](const port::Atlas& image,U){
            test.atlasWrites+=image.size()*4;
        }))return false;
        const bool reload=test.route && !std::strcmp(test.route,"load");
        if(reload && (i==600 || i==800 || i==1000 || i==1200)){
            // US Rev 1 Play publishes the active scene after file loading.
            // Reading it makes a missed doorway fail even with an active HUD.
            const U play=p.ram.get(0x5043e0);
            if(!p.ram.at(play,0x108))return false;
            const U scene=p.ram.get(play+0x104)&65535;
            std::printf("Reload frame %u scene %04x\n",i,scene);
            if(scene!=((i==600 || i==1000)?0x34u:0x55u))return false;
        }
        const bool resave=test.route && !std::strcmp(test.route,"resave");
        const bool explore=resave || (test.route && !std::strcmp(test.route,"explore"));
        const bool forest=explore || (test.route && !std::strcmp(test.route,"forest"));
        const bool outdoor=explore && (i==6050 || i==6150 || i==(resave?6220:6250) || i==6300 ||
                                       i==6450 || i==6500 || i==6800 || i==6850 || i==6950 || (resave && i==6330));
        if(test.capture && (forest?(i==5500 || i==5771 || i==5841 || outdoor):(i==0 || i==45 || i==135 || i==360 || i==720 || (reload && (i==800 || i==1000)) || i==1350 || i%300==0))){
            auto file=std::string(test.capture)+std::to_string(i);
            auto* f=std::fopen(file.c_str(),"wb");
            if(!f)return false;
            auto write=[f](const auto& data){
                U n=data.size();
                return std::fwrite(&n,4,1,f)==1 && (!n || std::fwrite(data.data(),sizeof(data[0]),n,f)==n);
            };
            const U version=0x354d5246; // FRM5 adds Draw::mipRecord
            bool ok=std::fwrite(&version,4,1,f)==1 && write(frame.draws) && write(frame.vertices) && write(frame.indices) && write(frame.pixels) &&
                    std::fwrite(frame.shadowStep,sizeof(float),4,f)==4;
            U meshes=U(frame.meshes.size());
            ok=ok && std::fwrite(&meshes,4,1,f)==1;
            for(const auto& g:frame.meshes)ok=ok && write(g->vertices) && write(g->indices);
            U atlases=U(frame.atlases.size());
            ok=ok && std::fwrite(&atlases,4,1,f)==1;
            for(const auto& image:frame.atlases)ok=ok && write(*image);
            if(std::fclose(f) || !ok)return false;
        }
        if(test.route){
            Wide pad=0;
            if(!std::strcmp(test.route,"new")){
                pad=(i==52 || i==255 || i==285)?8:(i>=150 && i%30==0)?1:0;
            }else if(forest && i>=5500){
                // From a fresh slot, walk from the bed to the exit, then let
                // the entrance camera settle outside the house.
                if(i<5520)pad=port::padSample(0,-.65f,.8f);
                else if(i<5535)pad=port::padSample(0,-.46f,.9f);
                else if(i<5548)pad=port::padSample(0,-.7f,.8f);
                else if(i<5560)pad=port::padSample(1,-.13f,1.f);
                else if(i<5590)pad=port::padSample(0,-.95f,-.32f);
                else if(i<5618)pad=port::padSample(0,-.45f,-.96f);
                // Open the save prompt and either confirm it or dismiss it,
                // climb down, roll across the clearing and talk to Saria.
                else if(!explore || i<5850)pad=0;
                else if(i<6180)pad=(i%9==0)?1:0;
                else if(i==6190)pad=4;
                else if(resave)pad=(i==6220 || i==6280)?1:0;
                else if(i==6280)pad=4;
                else if(i<6340)pad=0;
                else if(i<6420)pad=port::padSample(i%20==0?1:0,0,.98f);
                else if(i<6490)pad=port::padSample(i%20==0?1:0,.75f,.51f);
                else if(i<6600)pad=(i%10==0)?1:0;
                else if(i<6750)pad=port::padSample(i%20==0?1:0,-.35f,-.95f);
                else if(i==6790)pad=4;
                else if(i==6820 || i==6880)pad=1;
                else pad=0;
            }else if(reload && i>=600){
                // The loaded camera pivots from the table. Circle the table
                // until the door is centered, then run through the opening.
                if(i<655)pad=port::padSample(0,-1,0);
                else if(i<728)pad=port::padSample(0,0,-1);
                // Re-enter from the platform, then cross the doorway a
                // second time after the room and camera have reloaded.
                else if(i>=820 && i<872)pad=port::padSample(0,.37f,-1);
                else if(i>=1020 && i<1086)pad=port::padSample(0,0,-1);
            }else if(forest || reload){
                pad=i==52?8:i==140?64:(i>=180 && (i%30==0 || (i>260 && i%6==0)))?1:0;
            }else if(!std::strcmp(test.route,"menu"))pad=i==52?8:0;
            p.controls.publish(pad,0);
        }
        float pcm[3200];
        p.audio.mixer.render(pcm,1600);
        for(float sample:pcm)if(sample>0.00001f || sample< -0.00001f){++test.audible;break;}
        if(i%300==0 || outdoor)std::printf("frame %u draws %zu vertices %zu assets %u last %s\n",
            i,frame.draws.size(),frame.vertices.size()+frame.sharedVertices,p.loadedAssets,p.assetName.c_str());
        if(i+1==test.requested)p.cancelled=true;
        return true;
    };
    auto result=app.run(app.main,app.ram.base,run.requested?12000000ull*run.requested:50000000);
    std::printf("Presented %u frames %u draws, %u cues started %u unavailable, %u audible frames\n",
        app.submitted,app.drawCount,app.played,app.missingCues,run.audible);
    std::printf("Native calls %llu, compiled entries %llu, unbound kernel calls %llu, tick reads %llu, sleeps %llu (%llu ns)\n",
                (unsigned long long)app.requests,(unsigned long long)app.entries,(unsigned long long)app.rawRequests,
                (unsigned long long)app.tickReads,(unsigned long long)app.sleeps,(unsigned long long)app.sleepNanos);
    std::printf("Direct uniform uploads %llu\n",(unsigned long long)app.uniformCopies);
    std::printf("UI atlas bytes referenced %llu, uploaded %llu\n",
                (unsigned long long)run.atlasBytes,(unsigned long long)run.atlasWrites);
    const auto& cache=app.uiImages;
    std::printf("UI images %llu hits %llu misses, skipped hash bytes %llu, hashed %llu, skipped pixel conversions %llu, retained bytes %zu\n",
        (unsigned long long)cache.hits,(unsigned long long)cache.misses,
        (unsigned long long)cache.skippedHashBytes,(unsigned long long)cache.hashedBytes,
        (unsigned long long)cache.skippedPixels,cache.bytes());
    std::printf("Geometry bytes scene %llu, cache writes %llu, transient %llu\n",
                (unsigned long long)run.scene,(unsigned long long)run.uploaded,(unsigned long long)run.transient);
    std::printf("Sound sources started %u, refreshed %u, released %u\n",
                app.sourceStarts,app.sourceRefreshes,app.sourceReleases);
    std::printf("Weather channels started %u, lightning triggers %u\n",app.weatherStarts,app.weatherStrikes);
    std::printf("Prepared geometry %llu/%llu\n",(unsigned long long)port::geometryHits,
                (unsigned long long)port::modelRequests);
    std::printf("Prepared scene model references %llu/%llu, texture keys %llu/%llu\n",
        (unsigned long long)port::modelHits,(unsigned long long)port::modelRequests,
        (unsigned long long)port::textureHits,(unsigned long long)port::textureRequests);
    if(run.requested && app.submitted==run.requested){
        if(getenv("SARIA_CHECK_MUSIC") && !checkMusic(app)){
            std::fprintf(stderr,"Compiled music check failed\n");
            return 3;
        }
        if(data)munmap(data,app.assets.bytes);
        return 0;
    }
    auto& c=app.main;
    std::printf("status=%u pc=%08x target=%08x request=%x lr=%x slots=%llu calls=%llu %s\n",
       result,c.fault_pc,c.missing_target,c.svc,c.r[14],(unsigned long long)app.slots,
       (unsigned long long)app.requests,app.reason);
    std::printf("Loaded %u assets. Last request %s\n",app.loadedAssets,app.assetName.c_str());
    if(data)munmap(data,app.assets.bytes);
    return result==ok?0:1;
}
