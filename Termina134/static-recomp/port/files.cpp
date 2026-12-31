// SPDX-License-Identifier: GPL-2.0-or-later
#include "platform.hpp"
namespace saria::port {
namespace {
bool decodePath(const unsigned char* record,std::string& path) {
    if(!record)return false;
    path.clear();
    for(U i=0;i<128;++i){
        const U unit=U(record[i*2])|(U(record[1+i*2])<<8);
        if(!unit)break;
        if(i==127 || unit<32 || unit=='\\' || (unit>=0xd800 && unit<=0xdfff))return false;
        if(unit<128)path+=char(unit);
        else{
            if(unit>=2048){
                path+=char(0xe0|(unit>>12));
                path+=char(0x80|((unit>>6)&63));
            }else path+=char(0xc0|(unit>>6));
            path+=char(0x80|(unit&63));
        }
    }
    return !path.empty();
}
}
// Call back into a statically linked game routine on the requesting thread.
// Preserve the caller's actual heap ownership, stack and thread-local state.
U Platform::invoke(Context& caller,U function,U arg) {
    U result{};
    return callback(caller,function,arg,result)?result:0;
}
bool Platform::callback(Context& caller,U function,U arg,U& value) {
    constexpr U exit=0xfffffff0;
    auto child=caller;
    child.r[0]=arg;
    child.r[14]=exit;
    auto status=run(child,function,1000000);
    if(status!=bad_target || child.missing_target!=exit || child.r[13]!=caller.r[13])
    {
        return false;
    }
    value=child.r[0];
    return true;
}
// File-backed spans refer to the immutable pack. Keep the file offset
// independent of the process address so partial reads can arrive out of
// order, including reads beginning partway through a model archive.
bool Platform::mapArchive(Slice& archive,const unsigned char* data,Wide size){
    if(prefetchArchive && data && size)prefetchArchive(*this,data,size);
    if(!(assetName.ends_with(".zar") || assetName.ends_with(".zsi") ||
         assetName.ends_with(".cmb")))return true;
    if(!data || size>Memory::heapLimit)return false;
    archive={data,size};
    Wide length{};
    const auto* index=saria_asset(&assets,("@cmb/"+assetName).c_str(),&length);
    if(!index)return true;
    if(!archive.models.open(data,size,index,length)){
        reason="invalid model directory";
        return false;
    }
    auto* geometry=saria_asset(&assets,("@geo/"+assetName).c_str(),&length);
    if(geometry && !archive.models.geometry.open(geometry,length)){
        reason="invalid prepared geometry";
        return false;
    }
    return true;
}
void Platform::forgetArchives(U address,Wide bytes){
    if(!bytes)return;
    const Wide end=Wide(address)+bytes;
    auto it=archives.lower_bound(address);
    if(it!=archives.begin())--it;
    while(it!=archives.end() && it->first<end){
        const U base=it->first;
        auto span=it->second;
        const Wide limit=Wide(base)+span.bytes;
        if(limit<=address){++it;continue;}
        if(base<address){
            it->second.bytes=address-base;
            ++it;
        }else it=archives.erase(it);
        if(limit>end){
            span.first+=U(end-base);
            span.bytes=limit-end;
            archives.emplace(U(end),span);
            break;
        }
    }
}
void Platform::writeFileData(U dest,const unsigned char* data,Wide offset,U bytes,const Slice& source){
    auto* result=ram.at(dest,bytes);
    const auto* src=mods.lookup(data);
    std::memcpy(result,src+offset,bytes);
    mods.shuffle.apply(result,data,src,offset,bytes);
    rememberFileSlice(dest,offset,bytes,source);
}
void Platform::rememberFileSlice(U dest,Wide offset,U bytes,const Slice& source){
    forgetArchives(dest,bytes);
    if(!source.source || !bytes)return;
    Slice span=source;
    span.first=U(offset);
    span.bytes=bytes;
    auto next=archives.lower_bound(dest);
    if(next!=archives.end() && dest+bytes==next->first && next->second.source==span.source &&
       offset+bytes==next->second.first){
        span.bytes+=next->second.bytes;
        next=archives.erase(next);
    }
    if(next!=archives.begin()){
        auto& [base,left]=*std::prev(next);
        if(base+left.bytes==dest && left.source==span.source && left.first+left.bytes==offset){
            left.bytes+=span.bytes;
            return;
        }
    }
    archives.emplace_hint(next,dest,span);
}
bool Platform::readAsset(Context&,U request) {
    auto* record=ram.at(request,0x118);
    reason="invalid asset request";
    if(!record || record[9]>2)return false;
    std::string path;
    if(!decodePath(record+20,path))return false;
    constexpr U notFound=0xc8804478;
    Wide size{};
    const unsigned char* data{};
    std::vector<unsigned char> saved;
    if(path.starts_with("data:/")){
        reason="save file operation failed";
        Saves::Result rc;
        if(record[9]==1){
            const U length=ram.get(request+4);
            rc=saves.write(path,ram.at(ram.get(request+16),length),length);
        }else if(record[9]==2)rc=saves.erase(path);
        else rc=saves.readRecoverable(path,saved);
        if(rc==Saves::error)return false;
        if(record[9] || rc==Saves::missing){
            ram.put(request,rc==Saves::success?0:notFound);
            record[8]=1;
            return true;
        }
        data=saved.data();
        size=saved.size();
    }else{
        if(!path.starts_with("rom:/") || record[9])return false;
        assetName=path.substr(5);
        // The title marks reusable ROM requests at +10 and supplies a
        // file key at +0x114. Also compare the path to handle collisions.
        const U key=ram.get(request+0x114);
        if(record[10])data=romCache.lookup(key,assetName,size);
        if(!data){
            data=saria_asset(&assets,assetName.c_str(),&size);
            if(record[10] && size<=UINT32_MAX)romCache.remember(key,assetName,data,U(size));
        }
        if(!data && !ram.get(request+4)){
            bool optional=assetName.starts_with("actor/");
            // Some scenes (including k_home) ship the scene and room ZSI
            // files without a companion ZAR. Complete the file probe so the
            // linked loader can continue with its normal no-archive path.
            if(assetName.starts_with("scene/") && assetName.ends_with(".zar")){
                const auto scene=assetName.substr(0,assetName.size()-4)+"_info.zsi";
                Wide sceneBytes{};
                optional=saria_asset(&assets,scene.c_str(),&sceneBytes) && sceneBytes;
            }
            if(optional){
                ram.put(request,notFound);
                record[8]=1;
                return true;
            }
        }
    }
    if(!data || !size || size>64*1024*1024) {
        reason="missing or invalid packaged asset";
        return false;
    }
    const U heap=ram.get(request+12);
    const bool rom=path.starts_with("rom:/");
    const U page=ram.pageBytes();
    // Only map fresh pool allocations. A caller-owned buffer, an update to
    // a file slice or a save read must keep any neighboring bytes intact.
    const bool large=rom && heap<4 && packFd>=0 && page && size>=4ull*page && mods.lookup(data)==data && !mods.shuffle.contains(data);
    const Wide offset=large?packOffset+Wide(data-assets.data):0;
    U ptr{};
    if(heap==4) {
        if(size>ram.get(request+4))return false;
        ptr=ram.get(request+16);
    } else if(heap<4) {
        // Bit 1 selects the owner, bit 0 requests a tail allocation.
        ptr=assetPools[heap>>1].allocate(ram,U(size),heap&1,large?page:0,large?U(offset%page):0);
    }
    if(!ptr || !ram.at(ptr,size)){reason="invalid asset allocation";return false;}
    Slice archive{};
    if(rom && !mapArchive(archive,data,size))return false;
    if(large){
        if(!ram.loadArchive(ptr,data,U(size),packFd,offset))return false;
        rememberFileSlice(ptr,0,U(size),archive);
    }else writeFileData(ptr,data,0,U(size),archive);
    ram.put(request,0);
    ram.put(request+4,U(size));
    ram.put(request+16,ptr);
    record[8]=1;
    ++loadedAssets;
    return true;
}

bool Platform::flush(File& file){
    if(!file.dirty)return true;
    if(file.output.empty() || saves.write(file.output,file.buffer.data(),file.buffer.size())!=Saves::success){
        reason="save stream commit failed";
        return false;
    }
    file.dirty=false;
    return true;
}
bool Platform::flushSaves(){
    for(auto& file:files)if(!flush(file))return false;
    return true;
}
bool Platform::streamRequest(Context& c){
    auto* r=c.r;
    const U stream=r[0];
    reason="invalid native stream";
    if(!ram.at(stream,20))return false;
    const U handle=ram.get(stream)&~1u;
    auto* opened=lookupFile(handle);
    if(!opened)return false;
    auto& file=*opened;
    auto store=[&](U at,Wide value){
        return ram.put(at,U(value)) && ram.put(at+4,U(value>>32));
    };
    const Wide cursor=ram.get(stream+4)|(Wide(ram.get(stream+8))<<32);
    const Wide argument=r[2]|(Wide(r[3])<<32);
    if(c.svc==StreamLength){
        if(!ram.at(r[1],8))return false;
        store(stream+12,file.length);
        store(r[1],file.length);
    }else if(c.svc==StreamSeek){
        if(!ram.at(r[13],4))return false;
        const U origin=ram.get(r[13]);
        if(origin>2){r[0]=0xe0e046bd;return true;}
        const Wide base=origin==2?file.length:origin==1?cursor:0;
        // Negative displacements are represented in two's complement.
        const Wide target=base+argument;
        if(target>file.length || base>file.length){r[0]=0xe0e046c1;return true;}
        store(stream+4,target);
        store(stream+12,file.length);
    }else if(c.svc==StreamResize){
        if(file.output.empty() || !argument || argument>Saves::maxSize)return false;
        file.buffer.resize(argument);
        file.length=argument;
        file.data=file.buffer.data();
        file.dirty=true;
        store(stream+12,file.length);
        if(cursor>file.length)store(stream+4,file.length);
    }else{
        if(!ram.at(r[1],4))return false;
        U count=r[3];
        if(c.svc==StreamRead){
            count=cursor<file.length?U(std::min<Wide>(count,file.length-cursor)):0;
            if(count){
                auto* out=ram.at(r[2],count);
                if(!out)return false;
                writeFileData(r[2],file.data,cursor,count,file.archive);
            }
        }else if(count){
            if(file.output.empty() || cursor>Saves::maxSize || count>Saves::maxSize-cursor ||
               !ram.at(r[13],4) || !ram.at(r[2],count))return false;
            if(cursor+count>file.length){
                file.length=cursor+count;
                file.buffer.resize(file.length);
                file.data=file.buffer.data();
            }
            std::memcpy(file.buffer.data()+cursor,ram.at(r[2],count),count);
            file.dirty=true;
            const bool commit=ram.get(r[13])!=0;
            if(commit && !flush(file))return false;
            ram.put(stream,handle|U(!commit));
            store(stream+12,file.length);
        }
        store(stream+4,cursor+count);
        ram.put(r[1],count);
    }
    r[0]=0;
    return true;
}
// Raw positional reads are also used independently of the stream wrapper.
bool Platform::fileRequest(Context& c) {
    auto* r=c.r;
    reason="invalid native file request";
    if(c.svc==FileOpen){
        std::string path;
        if(!ram.at(r[0],4) || !decodePath(ram.terminated(r[1],256,2),path) ||
           (r[2]!=1 && r[2]!=6))return false;
        const bool write=r[2]==6;
        if(write && !path.starts_with("data:/"))return false;
        for(const auto& open:files)if(open.output==path && write){
            reason="save stream already open for writing";
            return false;
        }
        for(U i=0;i<files.size();++i){
            auto& file=files[i];
            if(file.open())continue;
            if(path.starts_with("data:/")){
                auto rc=write?saves.read(path,file.buffer):saves.readRecoverable(path,file.buffer);
                if(rc==Saves::missing && !write){r[0]=0xc8804478;return true;}
                if(rc==Saves::error)return false;
                if(write)file.output=path;
                file.data=file.buffer.data();
                file.length=file.buffer.size();
            }else{
                if(!path.starts_with("rom:/"))return false;
                assetName=path.substr(5);
                file.data=saria_asset(&assets,assetName.c_str(),&file.length);
                if(!file.data){
                    // The boot vertex bundle is mandatory. Other ROM queries
                    // can probe optional files and handle FS_NOT_FOUND.
                    if(assetName=="CmbVShader.shbin"){
                        reason="missing packaged file";
                        return false;
                    }
                    r[0]=0xc8804478;
                    return true;
                }
                if(!mapArchive(file.archive,file.data,file.length)){file={};return false;}
            }
            ++loadedAssets;
            // Bits 0 and 1 remain available to the SDK stream. Reopening a
            // slot must never authorize operations using an earlier handle.
            fileSerial=(fileSerial+1)&0xfffffu;
            file.handle=0x10000000u|(fileSerial<<8)|(i<<2);
            ram.put(r[0],file.handle);
            r[0]=0;
            return true;
        }
        return false;
    }
    const U handle=c.svc==FileClose?r[0]:r[1];
    if(!handle && c.svc==FileClose)return true;
    auto* opened=lookupFile(handle);
    if(!opened)return false;
    auto& file=*opened;
    if(c.svc==FileClose){
        if(!flush(file))return false;
        file={};
    }
    else if(c.svc==FileLength){
        if(!ram.at(r[0],8))return false;
        ram.put(r[0],U(file.length));
        ram.put(r[0]+4,U(file.length>>32));
    }else{
        const Wide at=r[2]|(Wide(r[3])<<32);
        if(!ram.at(r[13],8) || !ram.at(r[0],4))return false;
        const U dest=ram.get(r[13]),size=ram.get(r[13]+4);
        const Wide count=at<file.length?std::min<Wide>(file.length-at,size):0;
        if(count){
            auto* ptr=ram.at(dest,count);
            if(!ptr)return false;
            writeFileData(dest,file.data,at,U(count),file.archive);
        }
        ram.put(r[0],U(count));
    }
    r[0]=0;
    return true;
}
}
