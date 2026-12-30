// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/saves.hpp"
#include "mm3d/classic_saving.h"
#include <algorithm>
#include <span>

namespace saria::port {
// Android equivalent of DekUI ClassicSaving's Qt store. The namespace for
// these records is inaccessible to guest file requests. One atomic rename
// commits the permanent checkpoint and the optional single-use suspension.
struct ClassicStore {
    using Bytes=std::vector<unsigned char>;
    using View=std::span<const unsigned char>;
    static constexpr size_t size=0x13618,owl=0x351e,crc=0x1a88;
    static constexpr const char* paths[]={"data:/save0.bin","data:/save1.bin","data:/save2.bin"};
    static constexpr const char* names[]={".cycle0.v1",".cycle1.v1",".cycle2.v1"};
    static unsigned checksum(View data){
        unsigned value=0x1017;
        for(size_t i=0;i<data.size();++i){
            if(i!=crc && i!=crc+1)value^=data[i];
            for(int j=0;j<8;++j)value=(value>>1)^((value&1)?0xa001:0);
        }
        return value;
    }
    static bool valid(View x){
        return x.size()==size && x[0]=='M' && x[1]=='J' && x[2]=='R' && x[3]==8 &&
            checksum(x)==unsigned(x[crc]+256*x[crc+1]);
    }
    static bool same(View a,View b){return std::equal(a.begin(),a.end(),b.begin(),b.end());}
    unsigned slot;
    const Saves& fs;
    bool native(Bytes& b)const{
        return slot<3 && fs.joker && fs.read(paths[slot],b)==Saves::success && valid(b);
    }
    bool load(Bytes& b)const{
        if(slot>=3 || !fs.joker || fs.readNamed(names[slot],b)!=Saves::success ||
           (b.size()!=size+4 && b.size()!=2*size+4) ||
           b[0]!='C' || b[1]!='S' || b[2]!=1 || b[3]!=slot)return false;
        const auto data=View(b).subspan(4);
        return valid(data.first(size)) && !data[owl] &&
               (data.size()==size || (valid(data.last(size)) && data[size+owl]));
    }
    bool commit(const Bytes& b)const{
        Bytes readback;
        return slot<3 && fs.joker && fs.writeNamed(names[slot],b.data(),b.size())==Saves::success &&
               load(readback) && b==readback;
    }
    // Use the retail snapshot, including its native CRC and timestamp.
    // Reject stale or partial snapshots before replacing either file.
    bool permanent(View record)const{
        Bytes previous,readback;
        if(!valid(record) || record[owl] || !native(previous))return false;
        if(fs.write(paths[slot],record.data(),record.size())!=Saves::success)return false;
        if(native(readback) && same(record,readback)){
            Bytes data;
            if(finish(false,data))return true;
        }
        fs.write(paths[slot],previous.data(),previous.size());
        return false;
    }
    bool prepare(Bytes& out)const{
        Bytes previous,b;
        if(!native(previous) || !load(b))return false;
        const auto data=View(b).subspan(4);
        if(!same(previous,data.first(size)) && !same(previous,data.last(size)))return false;
        b.resize(size+4);
        out=std::move(b);
        return true;
    }
    bool finish(bool suspend,Bytes& pending)const{
        Bytes now;
        if(!native(now) || bool(now[owl])!=suspend)return false;
        if(!suspend)pending={'C','S',1,static_cast<unsigned char>(slot)};
        else if(pending.size()!=size+4)return false;
        pending.insert(pending.end(),now.begin(),now.end());
        return commit(pending);
    }
    bool suspended()const{
        Bytes state,active;
        return load(state) && state.size()==2*size+4 &&
            native(active) && same(active,View(state).last(size));
    }
    // File select serializes the copy again. Keep the destination's own
    // timestamp and CRC, with an independent fallback if the source was
    // suspended. Never rewrite either native save from a copy notification.
    bool copyTo(unsigned dest)const{
        if(slot>=3 || dest>=3 || dest==slot || !fs.joker)return false;
        ClassicStore target{dest,fs};
        Bytes src,copy,record;
        if(!native(src) || !target.native(copy))return false;
        if(load(record)){
            const auto body=View(record).subspan(4);
            const bool suspended=body.size()==2*size && same(src,body.last(size));
            if(suspended || same(src,body.first(size))){
                if(bool(copy[owl])!=suspended)return false;
                record[3]=static_cast<unsigned char>(dest);
                record.resize(4+(suspended?size:0));
                record.insert(record.end(),copy.begin(),copy.end());
                return target.commit(record);
            }
        }
        // An ordinary copy must not inherit the old destination's cycle.
        return fs.eraseNamed(names[dest])!=Saves::error;
    }
    template<class M> static bool copyCompleted(M& m,const Saves& fs,unsigned sp){
        // US 1.1 MM3D poller saves the owner and caller in {r4,r5,r6,lr}.
        if(!MM3D::ClassicSaving::enabled || m.Read(sp+12)!=0x5b8138 ||
           m.Read(0x5b8134)!=0xebef4aab)return false;
        const auto owner=m.Read(sp).value_or(0);
        if(!owner || m.Read(owner)!=0x63a570 || m.Read(0x63a570)!=0x5bbe00)return false;
        return ClassicStore{m.Read(owner+0x5c0).value_or(3),fs}.copyTo(
            m.Read(owner+0x5c8).value_or(3));
    }
    bool resume(View loaded)const{
        Bytes disk,b;
        if(loaded.size()!=size || !loaded[owl] || !native(disk) || !same(loaded,disk) ||
           !load(b) || b.size()!=2*size+4 || !same(loaded,View(b).last(size)))return false;
        b.resize(size+4);
        // Only after a successful full game load. If interrupted here, the
        // disk equality check prevents consuming a different slot or cycle.
        if(fs.write(paths[slot],b.data()+4,size)!=Saves::success ||
           !native(disk) || !same(disk,View(b).subspan(4)))return false;
        return commit(b);
    }
};
struct ClassicSession {
    unsigned pendingMask{};
    bool listed{};
    unsigned markers(const Saves& fs,bool listing){
        if(!listing || !MM3D::ClassicSaving::enabled){
            listed=false;return pendingMask=0;
        }
        if(!listed){
            pendingMask=0;
            for(unsigned i=0;i<3;++i)
                if(ClassicStore{i,fs}.suspended())pendingMask|=1u<<i;
            listed=true;
        }
        return pendingMask;
    }
    unsigned writer{},slot=3,quit{},countdown{};
    bool success{},suspend{},loaded{};
    ClassicStore::Bytes pending,arrival;
    unsigned arrivalSlot=3;
    template<class M> static unsigned current(M& m){return m.Read(0x7887f0).value_or(~0u)&65535;}
    template<class M> void begin(M& m,Saves& fs,unsigned handle,unsigned caller,unsigned ctx){
        success=false;writer=quit=countdown=0;pending.clear();arrival.clear();
        if(!MM3D::ClassicSaving::enabled || !handle)return;
        slot=current(m);
        if(slot>=3)return;
        // The AOT entry preserves the caller's LR on the guest stack. Only
        // these two callers own cycle and statue writes. Exclude file copies.
        suspend=caller==0x4bfd78;
        if(suspend){
            if(!ctx || handle!=ctx+0x3bec || (m.Read(ctx+0x13c).value_or(0)&65535)!=0x402 ||
               !ClassicStore{slot,fs}.prepare(pending))return;
        }else if(caller!=0x16f558 || handle!=ctx+0x148)return;
        writer=handle;
    }
    template<class M> void finish(M& m,Saves& fs,unsigned handle){
        if(!writer || writer!=handle)return;
        writer=0;
        if(!MM3D::ClassicSaving::enabled || !success || slot!=current(m) ||
           !ClassicStore{slot,fs}.finish(suspend,pending))return;
        if(suspend){quit=handle-0x3bec;countdown=20;}
    }
    template<class M> bool tick(M& m,unsigned ctx){
        if(!quit)return false;
        if(!MM3D::ClassicSaving::enabled || quit!=ctx || (m.Read(ctx+0x13c).value_or(0)&65535)!=0x402){
            quit=0;return false;
        }
        if(!countdown || --countdown)return false;
        // The embedded runtime owns the title session. Leave guest state
        // intact and retire it only after a verified suspend.
        quit=0;
        return true;
    }
    template<class M> void stageLoad(M& m,unsigned base){
        arrival.clear();
        const bool ready=loaded;loaded=false;
        if(!ready || base!=0x7751d8 || !MM3D::ClassicSaving::enabled ||
           !m.Mapped(base,ClassicStore::size))return;
        // The file details page reads the entire slot even on Cancel.
        // Retain the snapshot until a live player owns the scene.
        arrivalSlot=current(m);
        auto data=m.GetPointer(base);
        if(arrivalSlot<3 && data[ClassicStore::owl])
            arrival.assign(data,data+ClassicStore::size);
    }
    template<class M> bool enterPlay(M& m,Saves& fs){
        if(arrival.empty())return false;
        if(!MM3D::ClassicSaving::enabled || arrivalSlot!=current(m)){
            arrival.clear();return false;
        }
        const auto ctx=m.Read(0x72f5c0).value_or(0);
        if(!ctx || !m.Mapped(ctx,0x170))return false;
        const auto play=m.Read(ctx+0x16c).value_or(0);
        if(!play || !m.Mapped(play,0x20e0) ||
           (m.Read(play+0x13c).value_or(0)&65535)!=0x402 ||
           m.Read(play+0x4a8)!=play || !m.Read(play+0x20dc).value_or(0))return false;
        const bool consumed=ClassicStore{arrivalSlot,fs}.resume(arrival);
        arrival.clear();
        return consumed;
    }
};
}
