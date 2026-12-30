// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
namespace saria::port {
struct SoundBlocks { U strings{},info{},files{}; };
inline bool validSoundArchive(const unsigned char* data,Wide size,SoundBlocks* blocks=nullptr,U version=0x02000000) {
    if(!data || size<56 || std::memcmp(data,"CSAR",4))return false;
    auto word=[data](U at){U value;std::memcpy(&value,data+at,4);return value;};
    const U fileSize=word(12),headerSize=word(4)>>16;
    if((word(4)&65535)!=0xfeff || headerSize<56 || headerSize>fileSize ||
       word(8)!=version || fileSize>size || (word(16)&65535)!=3)return false;
    U seen=0;
    for(unsigned i=20;i<56;i+=12){
        const U type=word(i)&65535,offset=word(i+4),length=word(i+8);
        if(type==0x2000 && offset==~0u)continue;
        if(type<0x2000 || type>0x2002 || offset<headerSize || offset>fileSize ||
           length<8 || length>fileSize-offset)return false;
        constexpr const char* tags[]={"STRG","INFO","FILE"};
        if(std::memcmp(data+offset,tags[type-0x2000],4) || word(offset+4)>length)return false;
        const U bit=1u<<(type-0x2000);
        if(seen&bit)return false;
        seen|=bit;
        if(blocks){
            if(type==0x2000)blocks->strings=offset+8;
            if(type==0x2001)blocks->info=offset+8;
            if(type==0x2002)blocks->files=offset;
        }
    }
    return (seen&6)==6;
}
}
