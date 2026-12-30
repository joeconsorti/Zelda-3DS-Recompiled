// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/plus_memory.hpp"
#include "mm3d/single_screen_text.h"

namespace saria::port {
// DekUI supplies a padded c01 entry with room for the multi-page choice.
// The retail archive has only 74-102 bytes. Build a one-entry archive
// and let the game's lookup and parser consume the same v2 replacement.
// Never extend or edit the retail allocation or another language's data.
inline U owlMessage(PlusMemory& m,U self){
    namespace text=MM3D::SingleScreenText;
    if(!MM3D::ClassicSaving::enabled || !m.Mapped(self,20))return self;
    U base=*m.Read(self+4),entries=*m.Read(self+8),size=*m.Read(self+12);
    if(size<36 || size>0x1000000 || !m.Mapped(base,size) || entries!=base+16 ||
       m.Read(self+16)!=20 || m.Read(base)!=0x47534d47 || m.Read(base+4)!=1)return self;
    U count=*m.Read(base+8),lang=*m.Read(base+12);
    if(!count || count>(size-16)/20 || count>20000)return self;
    const auto& english=text::ClassicOwlReplacements[0];
    std::string_view original=english.original;
    if(lang!=2){
        original={};
        for(auto& d:MM3D::ClassicLocalizedText::Dialogues)if(d.language==lang)original=d.original;
    }
    if(original.empty() || original.size()>4096)return self;
    U low=0,high=count;
    while(low<high){
        U mid=(low+high)/2;
        if((*m.Read(entries+20*mid)&65535)<0xc01)low=mid+1;
        else high=mid;
    }
    if(low==count)return self;
    U at=entries+20*low;
    if((*m.Read(at)&65535)!=0xc01 || m.Read(at+8)!=0xff0001)return self;
    U offset=*m.Read(at+12),length=*m.Read(at+16);
    if(offset<16+20*count || offset>size || !length || length>size-offset || length>original.size())return self;
    auto strip=[](std::string_view v){
        while(!v.empty() && v.back()==0)v.remove_suffix(1);
        return v;
    };
    if(strip({reinterpret_cast<const char*>(m.GetPointer(base+offset)),length})!=strip(original))return self;
    if(!m.ram.reserveMessages())return self;
    constexpr U object=Memory::messageBase,archive=object+32,record=archive+16;
    std::memcpy(m.GetPointer(object),m.GetPointer(self),20);
    std::memcpy(m.GetPointer(archive),m.GetPointer(base),16);
    std::memcpy(m.GetPointer(record),m.GetPointer(at),20);
    m.Write(object+4,archive);m.Write(object+8,record);m.Write(object+12,36+U(original.size()));
    m.Write(archive+8,1);m.Write(record+12,36);m.Write(record+16,U(original.size()));
    std::memcpy(m.GetPointer(record+20),original.data(),original.size());
    return text::Apply(m,object,0xc01)?object:self;
}
}
