// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Narrow adapter for port/memory.hpp. The Windows archive reader uses
// Memory::loadArchive's copy path (fd=-1). Never replace live mappings.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#undef near
#undef far
#include <cstdint>
#include <io.h>
#include <cstring>
constexpr int PROT_READ=1, PROT_WRITE=2, MAP_PRIVATE=2, MAP_FIXED=16, MAP_ANONYMOUS=32;
constexpr int MADV_DONTNEED=4, _SC_PAGESIZE=30;
#define MAP_FAILED ((void*)(intptr_t)-1)
inline long sysconf(int query) {
    if(query!=_SC_PAGESIZE)return -1;
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    return long(info.dwPageSize);
}
inline void* mmap(void* p,size_t len,int prot,int flags,int fd,uint64_t off){
    if(fd>=0 && flags==MAP_PRIVATE && prot==PROT_READ && !p){
        auto file=(HANDLE)_get_osfhandle(fd);
        auto h=CreateFileMappingW(file,nullptr,PAGE_READONLY,0,0,nullptr);
        if(!h)return MAP_FAILED;
        auto view=MapViewOfFile(h,FILE_MAP_READ,off>>32,DWORD(off),len); CloseHandle(h);
        return view?view:MAP_FAILED;
    }
    if(!len || prot!=(PROT_READ|PROT_WRITE) || flags!=(MAP_PRIVATE|MAP_ANONYMOUS)
       || fd!=-1 || off || p)return MAP_FAILED;
    auto m=VirtualAlloc(nullptr,len,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    return m ? m : MAP_FAILED;
}
inline int munmap(void* p,size_t) { return (VirtualFree(p,0,MEM_RELEASE)||UnmapViewOfFile(p))?0:-1; }
inline int madvise(void* p,size_t len,int advice) {
    if(!p || advice!=MADV_DONTNEED)return -1;
    // MEM_RESET alone cannot guarantee zeroes.
    std::memset(p,0,len);
    return 0;
}
