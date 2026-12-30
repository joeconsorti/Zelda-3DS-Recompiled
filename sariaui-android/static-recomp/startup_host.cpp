// SPDX-License-Identifier: GPL-2.0-or-later
// Local diagnostic host only. Services here implement a narrow test contract.
// Serialize access to guest RAM. No OS handles, device IPC or game data on disk.
#include "runtime.hpp"
#include "pica_setup.hpp"
#include "display.hpp"
#ifdef SARIA_DRAW
#include "phone/draw.hpp"
#endif
#include <condition_variable>
#include <array>
#include <chrono>
#include <cstdlib>
#include <algorithm>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>
using namespace saria;

struct Host {
    static constexpr U base=0x100000, stack=0x10000000, tls=0x1ff82000;
    std::vector<unsigned char> ram=std::vector<unsigned char>(0x20000000-base);
    std::vector<unsigned char> signals{0}, sticky{0};
    struct Wait { U handles[16]{},count{},index{}; };
    std::array<Wait,24> waits{};
    std::array<U,24> wait_address{};
    std::array<bool,24> signaled{};
    enum Kind { None, Arbiter, Resource, Port, Event, Thread, Applet, Mutex, FileSystem, RomFile, ClosedFile, Graphics, Relay, Network, InputPage, Input, Config, Audio };
    std::vector<Kind> handles{None};
    U create(Kind k) { handles.push_back(k); signals.push_back(0); sticky.push_back(0); return 0x8000+U(handles.size()-1); }
    Kind lookup(U h) const { return h-0x8000<handles.size()?handles[h-0x8000]:None; }
    bool range(U a,U bytes) const { return a>=base && bytes<=ram.size() && a-base<=ram.size()-bytes; }
    bool store(U addr,U v) {
        if (!range(addr,4)) return false;
        std::memcpy(ram.data()+addr-base,&v,4);
        return true;
    }
    U allocated=0x4cb000;
    bool normal{},linear{},registered{};
    U notification{}, app_id{}, app_attrs{}, owner{}, recursion{};
    const std::chrono::steady_clock::time_point epoch=std::chrono::steady_clock::now();
    std::FILE* rom{};
    Wide rom_start{},rom_length{},bytes_read{};
    U reads{};
    bool scheduler_suspended{},accelerometer{},gyroscope{};
    U hid_page{},hid_addr{},hid_events[5]{};
    U audio_event{},audio_semaphore{},audio_mask{};
    // DSP word offsets in audio_core/hle/shared_memory.h order.
    static constexpr std::uint16_t layout[]={15,0xbfff,0x9e92,0x8680,0xa792,0x9430,
        0x8400,0x8540,0x9492,0x8710,0x8410,0xa912,0xaa12,0xaad2,0xac52,0xac5c};
    U pipe_pos=sizeof(layout);
    bool loaded{};
    char request[9]{};
    // Retain ordered configuration writes. No draw, transfer, completion
    // interrupt or readback is acknowledged without a renderer.
    struct Write { U addr,value,mask; };
    std::vector<Write> gpu_writes;
    PicaSetup pica;
#ifdef SARIA_DRAW
    draw::Renderer renderer;
    std::vector<U> screen;
    bool lcdBlack=true;
    U screenTransfers{};
    bool transferDisplay(const U* cmd) {
        U stride=cmd[3]&65535,w=cmd[4]&65535,h=cmd[4]>>16;
        bool scale=cmd[5]==0x1001000;
        if((cmd[5]!=0x1004 && cmd[5]!=0x1000 && !scale) || (scale && w!=480) || stride<w || stride>1024 || stride%8 ||
           h!=(cmd[3]>>16) || (h!=400 && h!=320) || (!scale && w!=240) || !range(cmd[1],4*stride*h) ||
           !range(cmd[2],3*240*h))return false;
        if(scale)w/=2;
        auto src=ram.data()+cmd[1]-base;
        auto dest=ram.data()+cmd[2]-base;
        if(src<dest+3*w*h && dest<src+4*stride*h)return false;
        if(h==400)screen.resize(w*h);
        for(U y=0;y<h;y++)for(U x=0;x<w;x++) {
            auto pixel=src+4*draw::Renderer::offset(scale?2*x:x,y,stride);
            unsigned char pair[4]{};
            if(scale) {
                for(U k=1;k<4;k++)pair[k]=(U(pixel[k])+pixel[k+4])/2;
                pixel=pair;
            }
            std::memcpy(dest+3*(y*w+x),pixel+1,3);
            if(h==400)screen[(w-1-x)*h+y]=0xff000000u|(U(pixel[3])<<16)|(U(pixel[2])<<8)|pixel[1];
        }
        ++screenTransfers;return true;
    }
#endif
    bool submit(U ptr,U bytes) {
#ifdef SARIA_DRAW
        draw::Renderer::Batch batch;
        renderer.reason=nullptr;
        bool ok=pica.submit(ram.data()+ptr-base,bytes,[this,&batch](const auto& regs,const auto& prior,const auto& pending,size_t end){
            return renderer.render(batch,regs,prior,std::span(pending).first(end),ram);
        });
        if(ok)renderer.commit(batch);
        return ok;
#else
        return pica.submit(ram.data()+ptr-base,bytes);
#endif
    }
    U transfers{};
    U gx_command=~0u,flushes{};
    U gpu_priority{},owner_priority{};
    U gpu_owner{}, relay_event{}, relay_handle{}, relay_addr{};
    U archive{};
    bool fs_initialized{};
    bool enabled{}, wakeup{}, transition{};
    std::mutex lock;
    std::condition_variable gate;
    bool failed{},shutdown{};
    Status workerStatus{};
    const char* workerReason{};
    U workerPc{},workerTarget{},workerSvc{},workerIpc{};
    U active{};
    std::vector<std::thread> workers;
    U event(bool persistent=false) {
        auto h=create(Event);
        sticky.at(h-0x8000)=persistent;
        return h;
    }
    bool ready(Wait& w,U slot) {
        for (U i=0;i<w.count;++i) {
            const U h=w.handles[i];
            if (lookup(h)==Mutex && (!owner || owner==tls+slot*512)) {
                owner=tls+slot*512;++recursion;
            } else if (lookup(h)==Event && signals.at(h-0x8000)) {
                if (!sticky.at(h-0x8000)) signals[h-0x8000]=false;
            } else continue;
            w.index=i;w.count=0;return true;
        }
        return false;
    }
    U blanks{};
    bool vblank() {
        if(!relay_addr || lookup(relay_event)!=Event || blanks>=120)return false;
        auto relay=ram.data()+relay_addr-base;
        if(relay[0]>=52 || relay[1]>=32 || (relay[3]&1))return false;
        std::this_thread::sleep_until(next_blank);
        next_blank=std::chrono::steady_clock::now()+std::chrono::nanoseconds(16666667);
        for(unsigned char id:{2,3}) {relay[12+(relay[0]+relay[1])%52]=id;++relay[1];}
        ++blanks;signals[relay_event-0x8000]=true;return true;
    }
    std::chrono::steady_clock::time_point next_blank=epoch+std::chrono::nanoseconds(16666667);
    bool resume_one() {
        std::unique_lock guard(lock);
        for (U i=1;i<=workers.size();++i) {
            if (!signaled[i] && !ready(waits[i],i)) continue;
            signaled[i]=false;
            active=i;gate.notify_all();
            gate.wait(guard,[this]{return !active;});
            return !failed;
        }
        return false;
    }
    struct Task {
        Host* host;
        Context c{};
        U last{},ipc{};
        const char* detail="Kernel service";
        const char* reason(Status status) const {
            switch(status) {
            case ok:return "Entry returned";
            case invalid_input:return "Invalid native input";
            case bad_memory:return "Guest memory access failed";
            case bad_return:return "Invalid return";
            case limit:return "Instruction budget exhausted";
            case bad_target:return "Unlinked branch destination";
            case host_failure:return detail;
            case unsupported:return "Unsupported instruction";
            default:break;
            }
            return "Unknown stop";
        }
        explicit Task(Host* h,U slot) : host(h) {
            c.base=base;c.ram=h->ram.data();c.size=U(h->ram.size());
            c.tls=tls+slot*512;c.remaining=5000000;c.opaque=this;
            c.service=[](void* arg,U id,U* r){
                auto& task=*static_cast<Task*>(arg);
                task.last=id;
                task.ipc=0;
                task.detail=id==0x22 ? "Thread arbiter wait" :
                    id==0x24 || id==0x25 ? "Event wait" : "Kernel service";
                return task.host->service(task,id,r);
            };
        }
        void report(const char* which,Status status) {
            std::printf("%s status=%u steps=%llu pc=%08x target=%08x svc=%02x ipc=%08x\n",
                which,U(status),static_cast<unsigned long long>(5000000-c.remaining),
                c.fault_pc,c.missing_target,last,ipc);
        }
    };
    bool service(Task& task,U id,U* r) {
        switch(id) {
        case 0x0a:
            if(r[0]>100000000 || r[1] || task.c.tls!=tls)return false;
            if(r[0])std::this_thread::sleep_for(std::chrono::nanoseconds(r[0]));
            if(!resume_one() && failed)return false;
            break;
        case 0x1f:
            if(hid_page && r[0]==hid_page) {
                if(hid_addr || r[1]!=0x10002000 || r[2]!=1 || r[3]!=0x10000000 || !range(r[1],4096))return false;
                hid_addr=r[1];std::memset(ram.data()+hid_addr-base,0,4096);break;
            }
            if (!relay_handle || r[0]!=relay_handle || relay_addr || r[1]!=0x10000000 ||
                r[2]!=3 || r[3]!=0x10000000 || !range(r[1],4096)) return false;
            relay_addr=r[1];std::memset(ram.data()+relay_addr-base,0,4096);break;
        case 0x17: if (r[1]>1) return false; r[1]=event(r[1]==1);break;
        case 0x18:case 0x19:
            if (lookup(r[0])!=Event) return false;
            signals.at(r[0]-0x8000)=id==0x18;break;
        case 0x28: {
            using Ticks=std::chrono::duration<Wide,std::ratio<1,268111856>>;
            const auto delta=std::chrono::steady_clock::now()-epoch;
            const auto ticks=std::chrono::duration_cast<Ticks>(delta).count();
            r[0]=U(ticks);r[1]=U(ticks>>32);return true;
        }
        case 0x22: {
            if (lookup(r[0])!=Arbiter || (r[1]&3) || !range(r[1],4)) return false;
            if (r[2]==0) {
                U left=std::int32_t(r[3])<0?~0u:r[3];
                for (U i=0;i<=workers.size() && left;++i)
                    if (wait_address[i]==r[1]) {
                        wait_address[i]=0;signaled[i]=true;--left;
                    }
                break;
            }
            if (r[2]!=1 && r[2]!=2) return false;
            U value;
            std::memcpy(&value,ram.data()+r[1]-base,4);
            if (std::int32_t(value)>=std::int32_t(r[3])) break;
            if (r[2]==2) store(r[1],value-1);
            const U slot=(task.c.tls-tls)/512;
            wait_address[slot]=r[1];
            if (slot) {
                std::unique_lock guard(lock);
                active=0;gate.notify_all();
                gate.wait(guard,[this,slot]{return shutdown || active==slot;});
                if (shutdown) return false;
            } else {
                while (!signaled[0]) if (!resume_one() && (failed || !vblank())) return false;
                signaled[0]=false;
            }
            break;
        }
        case 0x21: r[1]=create(Arbiter); break;
        case 0x38:
            if (r[1]!=0xffff8001u) return false;
            r[1]=create(Resource); break;
        case 0x3a:
            if (lookup(r[1])!=Resource || r[3]!=1 || !range(r[0],8)) return false;
            store(r[0],allocated); store(r[0]+4,0); break;
        case 0x23:
            if (lookup(r[0])!=Network && lookup(r[0])!=Config && lookup(r[0])!=ClosedFile && lookup(r[0])!=Resource && lookup(r[0])!=Applet && (lookup(r[0])!=Event || r[0]==notification)) return false;
            handles[r[0]-0x8000]=None; break;
        case 0x01: {
            if (r[4]!=3 || !r[3] || r[3]%4096 || r[3]>0x4000000-allocated) return false;
            bool large=r[0]==0x10003;
            if (!large && r[0]!=3) return false;
            U addr=large ? 0x14000000 : 0x08000000;
            bool& active=large ? linear : normal;
            if (active || (r[1] && r[1]!=addr)) return false;
            r[1]=addr;active=true;allocated+=r[3];break;
        }
        case 0x27:
            if (r[1]!=0xffff8000u) return false;
            r[1]=create(Thread);break;
        case 0x2d:
            if (!range(r[1],5) || std::memcmp(ram.data()+r[1]-base,"srv:",5)) return false;
            r[1]=create(Port);break;
        case 0x32: {
            Kind kind=lookup(r[0]);
            if (kind!=Port && kind!=Applet && kind!=FileSystem && kind!=RomFile && kind!=Config && kind!=Input && kind!=Network && kind!=Graphics && kind!=Audio) return false;
            const U buf=task.c.tls+128;
            U q[14];
            if (!range(buf,sizeof(q))) return false;
            std::memcpy(q,ram.data()+buf-base,sizeof(q));
            task.ipc=q[0];
            task.detail=kind==Graphics?"Graphics service":kind==Audio?"Audio service":
                kind==Applet?"Applet service":kind==Input?"Input service":
                kind==Config?"System configuration":kind==Network?"Offline scheduler":
                kind==Port?"Service manager":"Filesystem";
            if(kind==Config) {
                if(q[0]==0x20000) {
                    store(buf,0x20080);store(buf+4,0);store(buf+8,1); // USA
                } else if(q[0]==0x10082 && q[1]==1 && (q[2]==0x70001||q[2]==0xa0002) && q[3]==0x1c && range(q[4],1)) {
                    ram[q[4]-base]=1; // Stereo or English
                    store(buf,0x10042);store(buf+4,0);store(buf+8,q[3]);store(buf+12,q[4]);
                } else if(q[0]==0x10082 && q[1]==32 && q[2]==0x50005 && q[3]==0x20c && range(q[4],32)) {
                    // Same default camera geometry as core/hle/service/cfg/cfg_defaults.cpp.
                    constexpr float camera[]={62,289,76.8f,46.08f,10,5,55.58f,21.57f};
                    std::memcpy(ram.data()+q[4]-base,camera,sizeof(camera));
                    store(buf,0x10042);store(buf+4,0);store(buf+8,q[3]);store(buf+12,q[4]);
                } else {std::printf("Config %08x %x %x %x %x %x\n",q[0],q[1],q[2],q[3],q[4],q[5]);return false;}
            } else if(kind==Input) {
                if(hid_addr && q[0]>=0x110000 && q[0]<=0x140000 && !(q[0]&65535)) {
                    bool accel=q[0]<=0x120000;
                    bool& on=accel?accelerometer:gyroscope;
                    on=(q[0]&0x10000)!=0;
                    if(on) {
                        // Stationary startup profile. No physical sensor stream yet.
                        if(accel) {
                            store(hid_addr+0x108+24+4,512);
                            store(hid_addr+0x108+32+4,512);
                        }
                        signals[hid_events[accel?2:3]-0x8000]=true;
                    }
                    store(buf,q[0]|0x40);store(buf+4,0);break;
                }
                if(hid_addr && q[0]==0x150000) {
                    store(buf,0x150080);store(buf+4,0);store(buf+8,std::bit_cast<U>(14.375f));break;
                }
                if(hid_addr && q[0]==0x160000) {
                    constexpr std::int16_t calibration[]={0,6700,-6700,0,6700,-6700,0,6700,-6700,0};
                    store(buf,0x160180);store(buf+4,0);
                    std::memcpy(ram.data()+buf+8-base,calibration,sizeof(calibration));break;
                }
                if(q[0]!=0xa0000||hid_page)return false;
                hid_page=create(InputPage);
                store(buf,0xa0047);store(buf+4,0);store(buf+8,5u<<26);store(buf+12,hid_page);
                for(U i=0;i<5;++i){hid_events[i]=event();store(buf+16+i*4,hid_events[i]);}
            } else if(kind==Network) {
                if(q[0]==0x80040 && !q[1])scheduler_suspended=true;
                else if(q[0]==0x90000)scheduler_suspended=false;
                else return false;
                store(buf,(q[0]&0xffff0000)|0x40);store(buf+4,0);
            } else if(kind==Audio) {
                if(q[0]==0x1100c2 && !loaded && q[1]==0xbe0c && q[2]==255 && q[3]==255 &&
                   q[4]==((q[1]<<4)|10) && range(q[5],q[1])) {
                    auto component=ram.data()+q[5]-base;
                    if(std::memcmp(component+0x100,"DSP1",4))return false;
                    loaded=true;
                    store(buf,0x110082);store(buf+4,0);store(buf+8,1);store(buf+12,q[4]);store(buf+16,q[5]);
                } else if(loaded && q[0]==0x160000 && !audio_semaphore) {
                    audio_semaphore=event();
                    store(buf,0x160042);store(buf+4,0);store(buf+8,0);store(buf+12,audio_semaphore);
                } else if(loaded && q[0]==0x170040) {
                    audio_mask=q[1];store(buf,0x170040);store(buf+4,0);
                } else if(loaded && q[0]==0x150082 && q[1]==2 && q[2]==2 && lookup(q[4])==Event) {
                    audio_event=q[4];store(buf,0x150040);store(buf+4,0);
                } else if(loaded && q[0]==0xd0082 && q[1]==2 && q[2]==4 && q[3]==0x10402 &&
                          range(q[4],4) && lookup(audio_event)==Event && audio_mask==0x2000) {
                    if(ram[q[4]-base]!=0 || pipe_pos!=sizeof(layout)) return false;
                    pipe_pos=0;
                    store(buf,0xd0040);store(buf+4,0);
                } else if(loaded && q[0]==0x70040 && q[1]==0x4000 && lookup(audio_event)==Event) {
                    if(pipe_pos==0)signals[audio_event-0x8000]=true;
                    store(buf,0x70040);store(buf+4,0);
                } else if(loaded && (q[0]==0x1000c0 || q[0]==0xe00c0) && q[1]==2) {
                    U desc[2];
                    if(!range(buf+0x100,8))return false;
                    std::memcpy(desc,ram.data()+buf+0x100-base,8);
                    U size=q[3]&65535,dest=desc[1];
                    if((desc[0]&16383)!=2 || size>(desc[0]>>14) || !range(dest,size))return false;
                    if(size>sizeof(layout)-pipe_pos) {
                        if(q[0]==0xe00c0)return false;
                        size=0;
                    }
                    std::memcpy(ram.data()+dest-base,reinterpret_cast<const unsigned char*>(layout)+pipe_pos,size);
                    pipe_pos+=size;
                    bool attempt=q[0]==0x1000c0;
                    store(buf,attempt?0x100082:0xe0042);store(buf+4,0);
                    if(attempt)store(buf+8,size);
                    store(buf+(attempt?12:8),(size<<14)|2);store(buf+(attempt?16:12),dest);
                } else if(loaded && q[0]==0x1f0000) {
                    store(buf,0x1f0080);store(buf+4,0);store(buf+8,0); // Speaker profile
                } else if(loaded && q[0]==0xc0040 && q[1]<0x20000) {
                    store(buf,0xc0080);store(buf+4,0);store(buf+8,0x1ff40000+q[1]*2);
                } else return false;
            } else if (kind==Graphics) {
#ifdef SARIA_DRAW
                if(q[0]==0xb0040 && q[1]<=1){lcdBlack=q[1]!=0;store(buf,0xb0040);store(buf+4,0);break;}
#endif
                if (q[0]==0x80082 && q[4]==0xffff8001u && range(q[1],q[2])) {
                    std::atomic_thread_fence(std::memory_order_seq_cst);
                    ++flushes;store(buf,0x80040);store(buf+4,0);break;
                }
                if (q[0]==0x1e0080 && q[1]<64 && q[2]<64) {
                    gpu_priority=q[1];owner_priority=q[2];store(buf,0x1e0040);store(buf+4,0);
                    break;
                }
                if (q[0]==0xc0000 && relay_addr && gpu_owner==r[0]) {
                    auto queue=ram.data()+relay_addr-base+0x800;
                    if (queue[0]>=15 || queue[1]>15 || queue[2] || queue[3]) return false;
                    while(queue[1]) {
                        U cmd[8];
                        std::memcpy(cmd,queue+32*(1+queue[0]),32);
                        gx_command=cmd[0]&255;
                        if (gx_command==1 && !(cmd[0]&0xff0000)) {
                            auto relay=ram.data()+relay_addr-base;
                            if (relay[0]>=52 || relay[1]>=52 || lookup(relay_event)!=Event ||
                                !range(cmd[1],cmd[2]))return false;
                            if(!submit(cmd[1],cmd[2])) {
                                task.detail=pica.blocked==0x22f?"Indexed draw needs a renderer":
                                    pica.blocked==0x22e?"Draw needs a renderer":"Unsupported graphics list";
#ifdef SARIA_DRAW
                                if(pica.blocked==0x22f && renderer.reason)task.detail=renderer.reason;
#endif
                                return false;
                            }
                            relay[12+(relay[0]+relay[1])%52]=5;
                            ++relay[1];signals[relay_event-0x8000]=true;
                            queue[0]=(queue[0]+1)%15;--queue[1];
                            continue;
                        }
#ifdef SARIA_DRAW
                        if (gx_command==3 && !(cmd[0]&0xff0000) && (cmd[5]==0x1004 || cmd[5]==0x1000 || cmd[5]==0x1001000)) {
                            auto relay=ram.data()+relay_addr-base;
                            if(relay[0]>=52 || relay[1]>=52 || lookup(relay_event)!=Event ||
                               !transferDisplay(cmd))return false;
                            relay[12+(relay[0]+relay[1])%52]=4;
                            ++relay[1];signals[relay_event-0x8000]=true;
                            queue[0]=(queue[0]+1)%15;--queue[1];
                            continue;
                        }
#endif
                        if (gx_command==3 && cmd[3]==0x800080 && cmd[4]==cmd[3] &&
                            cmd[5]==0x4400 && !(cmd[0]&0xff0000)) {
                            auto relay=ram.data()+relay_addr-base;
                            if (relay[0]>=52 || relay[1]>=52 || lookup(relay_event)!=Event ||
                                !range(cmd[1],32768) || !range(cmd[2],32768) ||
                                (cmd[1]<cmd[2]+32768 && cmd[2]<cmd[1]+32768) ||
                                !detile(ram.data()+cmd[1]-base,ram.data()+cmd[2]-base)) {
                                task.detail="RGBA4 graphics transfer failed";return false;
                            }
                            ++transfers;
                            relay[12+(relay[0]+relay[1])%52]=4;
                            ++relay[1];signals[relay_event-0x8000]=true;
                            queue[0]=(queue[0]+1)%15;--queue[1];
                            continue;
                        }
                        if (gx_command!=5 || (cmd[0]&0xff0000)) {
                            std::printf("GX %x %x %x %x %x %x %x %x\n",cmd[0],cmd[1],cmd[2],cmd[3],cmd[4],cmd[5],cmd[6],cmd[7]);
                            return false;
                        }
                        for(U i=1;i<=5;i+=2) if(cmd[i+1]&&!range(cmd[i],cmd[i+1]))return false;
                        // One owner of coherent CPU memory. No separate device cache yet.
                        std::atomic_thread_fence(std::memory_order_seq_cst);
                        ++flushes;queue[0]=(queue[0]+1)%15;--queue[1];
                    }
                    store(buf,0xc0040);store(buf+4,0);
                } else if ((q[0]==0x10082 || q[0]==0x20084) && gpu_owner==r[0] && relay_addr) {
                    U addr=q[1],size=q[2];
                    bool masked=q[0]==0x20084;
                    if (!size || size>128 || ((addr|size)&3) || addr>0x420000-size ||
                        q[3]!=((size<<14)|2) || !range(q[4],size) || gpu_writes.size()+size/4>4096 ||
                        (masked && (q[5]!=((size<<14)|0x402) || !range(q[6],size)))) return false;
                    for(U i=0;i<size;i+=4) {
                        Write item{addr+i,0,~0u};
                        std::memcpy(&item.value,ram.data()+q[4]-base+i,4);
                        if(masked) std::memcpy(&item.mask,ram.data()+q[6]-base+i,4);
                        gpu_writes.push_back(item);
                    }
                    store(buf,(q[0]&0xffff0000)|0x40);store(buf+4,0);
                } else if (q[0]==0x160042 && !gpu_owner && q[3]==0xffff8001u && !q[1]) {
                    gpu_owner=r[0];store(buf,0x160040);store(buf+4,0);
                } else if (q[0]==0x130042 && !relay_handle && lookup(q[3])==Event) {
                    relay_event=q[3];relay_handle=create(Relay);
                    store(buf,0x130082);store(buf+4,0x2a07);store(buf+8,0);
                    store(buf+12,0);store(buf+16,relay_handle);
                } else return false;
            } else if (kind==RomFile) {
                if (q[0]==0x080200c2 && (q[4]&15)==12) {
                    const Wide offset=(Wide(q[2])<<32)|q[1];
                    if (!q[3] || q[3]>(q[4]>>4) || !range(q[5],q[3]) || offset>rom_length) return false;
                    const U bytes=U(std::min<Wide>(q[3],rom_length-offset));
                    if (std::fseek(rom,long(rom_start+offset),SEEK_SET) ||
                        std::fread(ram.data()+q[5]-base,1,bytes,rom)!=bytes) return false;
                    ++reads;bytes_read+=bytes;
                    store(buf,0x08020082);store(buf+4,0);store(buf+8,bytes);
                    store(buf+12,(q[4]&~15u)|8u);store(buf+16,q[5]);
                } else if (q[0]==0x08080000) {
                    handles[r[0]-0x8000]=ClosedFile;store(buf,0x08080040);store(buf+4,0);
                } else if (q[0]==0x08040000) {
                    store(buf,0x080400c0);store(buf+4,0);
                    store(buf+8,U(rom_length));store(buf+12,U(rom_length>>32));
                } else return false;
            } else if (kind==FileSystem) {
                if (q[0]==0x80e0080 && archive && q[1]==archive && !q[2]) {
                    archive=0;store(buf,0x80e0040);store(buf+4,0);break;
                }
                // Test profile has a private, empty read-only save archive.
                if(q[0]==0x80201c2 && archive && q[2]==archive && !q[3] && q[4]==4 && q[6]==1 &&
                   q[5]>=2 && q[5]<=1024 && !(q[5]&1) && q[8]==((q[5]<<14)|2) && range(q[9],q[5])) {
                    store(buf,0x8020042);store(buf+4,0xc8804470);store(buf+8,0x10);store(buf+12,0);break;
                }
                if (q[0]==0x80c00c2 && fs_initialized && q[1]==4 && q[2]==1 && q[3]==1 && q[4]==0x4002 && range(q[5],1) && !archive) {
                    archive=1;store(buf,0x80c00c0);store(buf+4,0);store(buf+8,archive);store(buf+12,0);break;
                }
                if (q[0]==0x08010002 && q[1]==32 && !fs_initialized) {
                    fs_initialized=true;store(buf,0x08010040);store(buf+4,0);
                } else if (q[0]==0x08030204 && fs_initialized && rom && q[2]==3 &&
                           q[3]==1 && q[4]==1 && q[5]==2 && q[6]==12 && q[7]==1 &&
                           range(q[12],12)) {
                    U path[3];std::memcpy(path,ram.data()+q[12]-base,12);
                    if (path[0] || path[1] || path[2]) return false;
                    store(buf,0x08030042);store(buf+4,0);store(buf+8,0x10);store(buf+12,create(RomFile));
                } else return false;
            } else if (kind==Applet) {
                if (q[0]==0x10040) {
                    store(buf,0x100c2);store(buf+4,0);store(buf+8,q[1]);
                    store(buf+12,0);store(buf+16,0);store(buf+20,create(Mutex));
                } else if (q[0]==0x20080 && !app_id && q[1]) {
                    app_id=q[1];app_attrs=q[2];wakeup=true;
                    store(buf,0x20043);store(buf+4,0);store(buf+8,0x04000000);
                    store(buf+12,event());const U param=event();store(buf+16,param);signals[param-0x8000]=true;
                } else if ((q[0]==0xd0080 || q[0]==0xe0080) && wakeup && q[1]==app_id) {
                    U address{};std::memcpy(&address,ram.data()+buf+0x104-base,4);
                    if (!range(address,q[2]) || q[2]>4096) return false;
                    if (q[0]==0xd0080) wakeup=false;
                    store(buf,(q[0]&0xffff0000u)|0x104u);store(buf+4,0);store(buf+8,0);
                    store(buf+12,1);store(buf+16,0);store(buf+20,0x10);store(buf+24,0);
                    store(buf+28,(q[2]<<14)|2u);store(buf+32,address);
                    std::memset(ram.data()+address-base,0,q[2]);
                } else if (q[0]==0x4b00c2) {
                    U address{};std::memcpy(&address,ram.data()+buf+0x104-base,4);
                    std::printf("utility %x input %x output %x\n",q[1],q[2],q[3]);
                    if (!((q[1]==4 && q[2]==1) || ((q[1]==6 || q[1]==7) && q[2]==4)) || q[3]!=1 || !range(address,1)) return false;
                    ram[address-base]=q[1]==6 && !transition;if (q[1]!=4) transition=q[1]==6;
                    store(buf,0x4b0082);store(buf+4,0);store(buf+8,0);store(buf+12,0x4002);store(buf+16,address);
                } else if (q[0]==0x430040 && enabled && q[1]==app_id) {
                    store(buf,0x430040);store(buf+4,0);
                } else if (q[0]==0x30040 && app_id && !enabled && q[1]==app_attrs) {
                    enabled=true;store(buf,0x30040);store(buf+4,0);
                } else return false;
            } else if (q[0]==0x50100 && registered && q[3]==5 && !std::memcmp(q+1,"cfg:u",5)) {
                store(buf,0x50042);store(buf+4,0);store(buf+8,0x10);store(buf+12,create(Config));
            } else if (q[0]==0x50100 && registered && q[3]==8 && !std::memcmp(q+1,"hid:USER",8)) {
                store(buf,0x50042);store(buf+4,0);store(buf+8,0x10);store(buf+12,create(Input));
            } else if (q[0]==0x50100 && registered && q[3]==5 && !std::memcmp(q+1,"ndm:u",5)) {
                store(buf,0x50042);store(buf+4,0);store(buf+8,0x10);store(buf+12,create(Network));
            } else if (q[0]==0x50100 && registered && q[3]==8 && !std::memcmp(q+1,"dsp::DSP",8)) {
                store(buf,0x50042);store(buf+4,0);store(buf+8,0x10);store(buf+12,create(Audio));
            } else if (q[0]==0x50100 && registered && q[3]==8 && !std::memcmp(q+1,"gsp::Gpu",8)) {
                store(buf,0x50042);store(buf+4,0);store(buf+8,0x10);store(buf+12,create(Graphics));
            } else if (q[0]==0x50100 && registered && q[3]==7 && !std::memcmp(q+1,"fs:USER",7)) {
                store(buf,0x50042);store(buf+4,0);store(buf+8,0x10);store(buf+12,create(FileSystem));
            } else if (q[0]==0x50100 && registered && q[3]==5 && !std::memcmp(q+1,"APT:U",5)) {
                store(buf,0x50042);store(buf+4,0);store(buf+8,0x10);store(buf+12,create(Applet));
            } else if (q[0]==0x10002 && q[1]==32 && !registered) {
                registered=true;
                store(buf,0x10040);store(buf+4,0);
            } else if (q[0]==0x20000 && registered && !notification) {
                notification=event();
                store(buf,0x20042);store(buf+4,0);store(buf+8,0);store(buf+12,notification);
            } else {
                if (q[0]==0x50100) { std::memcpy(request,q+1,8); std::printf("Requested service %.8s\n",request); }
                return false;
            }
            break;
        }
        case 8: {
            if (workers.size()+1>=waits.size() || task.c.tls!=tls || !range(r[3]-4,4)) return false;
            U pc=r[1],arg=r[2],sp=r[3];
            std::unique_lock guard(lock);
            const U slot=U(workers.size())+1;
            active=slot;
            workers.emplace_back([this,pc,arg,sp,slot]{
                Task child(this,slot);
                child.c.r[0]=arg;child.c.r[13]=sp;
                auto status=saria_start(&child.c,pc);
                std::lock_guard finish(lock);
                if(!shutdown)std::printf("reason %s\n",child.reason(status));
                child.report(shutdown && status==host_failure ? "worker (cancelled at shutdown)" : "worker",status);
                if (!shutdown && !failed) {
                    failed=true;
                    workerStatus=status;workerReason=child.reason(status);
                    workerPc=child.c.fault_pc;workerTarget=child.c.missing_target;
                    workerSvc=child.last;workerIpc=child.ipc;
                }
                active=0;gate.notify_all();
            });
            gate.wait(guard,[this]{return !active;});
            if (failed) return false;
            r[1]=create(Thread);
            break;
        }
        case 0x14:
            if (lookup(r[0])!=Mutex || owner!=task.c.tls || !recursion) return false;
            if (--recursion==0) owner=0;
            break;
        case 0x24:case 0x25: {
            const U slot=(task.c.tls-tls)/512;
            auto& wait=waits[slot];
            if (id==0x24) {
                if (r[2]!=0xffffffffu || r[3]!=0xffffffffu) return false;
                wait.count=1;wait.handles[0]=r[0];
            } else {
                if (!r[2] || r[2]>16 || r[3]!=0 || r[0]!=0xffffffffu ||
                    r[4]!=0xffffffffu || !range(r[1],4*r[2])) return false;
                wait.count=r[2];std::memcpy(wait.handles,ram.data()+r[1]-base,4*wait.count);
            }
            for (U i=0;i<wait.count;++i)
                if (lookup(wait.handles[i])!=Event && lookup(wait.handles[i])!=Mutex) return false;
            if (!ready(wait,slot)) {
                if (slot==0) {
                    do { if (!resume_one() && (failed || !vblank())) return false; } while (!ready(wait,0));
                } else {
                    std::unique_lock guard(lock);
                    active=0;gate.notify_all();
                    gate.wait(guard,[this,slot]{return shutdown || active==slot;});
                    if (shutdown) return false;
                }
            }
            if (id==0x25) r[1]=wait.index;
            break;
        }
        default: return false;
        }
        r[0]=0;return true;
    }
    void stop() {
        { std::lock_guard guard(lock);shutdown=true;gate.notify_all(); }
        for (auto& worker:workers) worker.join();
    }
};
#ifndef SARIA_EMBED_HOST
int main(int argc,char** argv) {
    Host host;
    if (argc!=4) return 2;
    host.rom=std::fopen(argv[1],"rb");
    host.rom_start=std::strtoull(argv[2],nullptr,10);
    host.rom_length=std::strtoull(argv[3],nullptr,10);
    if (!host.rom || std::fseek(host.rom,0,SEEK_END)) return 2;
    long length=std::ftell(host.rom);
    if (length<0 || host.rom_start>Wide(length) || host.rom_length>Wide(length)-host.rom_start) return 2;
    if (std::fread(host.ram.data(),1,4567040,stdin)!=4567040 || std::fgetc(stdin)!=EOF) return 2;
    host.store(0x1ff80040,0x4000000);
    Host::Task task(&host,0);
    task.c.r[13]=Host::stack;
    auto status=saria_run(&task.c);
    task.report("main",status);
    std::printf("%s, register %03x vertices %u\n",task.reason(status),host.pica.blocked,host.pica.vertices);
    std::printf("Applet %08x enabled %d, unresolved object %08x, target %08x\n",
                host.app_id,host.enabled,task.c.r[0],task.c.missing_target);
    host.stop();
    std::printf("GPU configuration %zu writes, %zu PICA writes, %u flushes\n",host.gpu_writes.size(),host.pica.writes.size(),host.flushes);
    std::fclose(host.rom);
    std::printf("RomFS reads %u bytes %llu\n",host.reads,static_cast<unsigned long long>(host.bytes_read));
    return status==ok?0:1;
}
#endif
