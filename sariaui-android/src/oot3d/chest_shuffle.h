// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace saria::port {
// The two upstream 3DS randomizers identify a chest by scene and the low
// five flag bits. We work one level earlier, on each room's actor table.
// Source references and MIT notices are in tools/mods/randomizers/.
class ChestShuffle {
    using Byte=unsigned char;
    using U32=std::uint32_t;
    struct Change { U32 at; std::uint16_t before,after; };
    std::unordered_map<const Byte*,std::vector<Change>> edits;
    struct Slot {const Byte* base; U32 at; std::uint16_t params;};
    static U32 word(const Byte* p){U32 x;std::memcpy(&x,p,4);return x;}
    static std::uint16_t half(const Byte* p){std::uint16_t x;std::memcpy(&x,p,2);return x;}
    static bool eligible(unsigned id,bool moon){
        // Ordinary money and supplies only. 0x11 is a stray fairy in MM.
        if(moon)return id>=1 && id<=7;
        return id==1 || (id>=0x48 && id<=0x4e) || id==0x55 || id==0x56 ||
               (id>=0x65 && id<=0x68);
    }
    static void room(std::vector<Slot>& out,const Byte* base,size_t size,bool moon){
        if(size<24 || std::memcmp(base,moon?"ZSI\11":"ZSI\1",4))return;
        for(size_t p=16;p+8<=size && p<16+8*64;p+=8){
            if(base[p]==0x14)return;
            if(base[p]!=1)continue;
            const U32 count=base[p+1],rel=word(base+p+4);
            if(!count || rel%4 || 16ull+rel+16ull*count>size)return;
            for(U32 i=0;i<count;++i){
                const U32 at=16+rel+i*16;
                const auto actor=half(base+at),params=half(base+at+14);
                if((moon?(actor&0xfff):actor)!=(moon?6:10))continue;
                if(eligible((params>>5)&127,moon))out.push_back({base,at+14,params});
            }
            return;
        }
    }
public:
    size_t changed{},eligibleCount{};
    template<class Assets> void init(const Assets& pack,bool moon,U32 seed){
        edits.clear();changed=eligibleCount=0;
        if(!seed)return;
        std::array<std::vector<Slot>,2> sets;
        // A verified SARPCK01 index is sorted. The permutation is independent
        // of file enumeration, CPU architecture and standard library.
        for(U32 i=0;i<pack.count;++i){
            const Byte* rec=pack.data+16+24*i;
            const std::string_view name(reinterpret_cast<const char*>(pack.data+word(rec)),word(rec+4));
            if(!name.starts_with(moon?"scenes/":"scene/") || !name.ends_with("_info.zsi"))continue;
            // Do not change the treasure chest minigames.
            if(name.find("takara")!=name.npos ||
               name.find("tbox")!=name.npos || name.find("treasure")!=name.npos)continue;
            room(sets[name.ends_with("_dd_info.zsi")],pack.data+word(rec+8),word(rec+16),moon);
        }
        U32 state=seed+(moon?0x4502a15bu:0x712d0a21u);
        auto next=[&](){
            U32 x=state+=0x9e3779b9u;
            x=(x^(x>>16))*0x85ebca6bu;x=(x^(x>>13))*0xc2b2ae35u;
            return x^(x>>16);
        };
        for(auto& slots:sets){
            eligibleCount+=slots.size();
            std::vector<unsigned> pool;
            for(auto s:slots)pool.push_back(s.params&0xfe0);
            for(size_t i=pool.size();i>1;--i){
                const U32 n=U32(i),threshold=(0u-n)%n;
                U32 r;do{r=next();}while(r<threshold);
                std::swap(pool[i-1],pool[r%n]);
            }
            for(size_t i=0;i<slots.size();++i){
                auto s=slots[i];
                const auto value=std::uint16_t((s.params&~0xfe0)|pool[i]);
                if(value==s.params)continue;
                edits[s.base].push_back({s.at,s.params,value});++changed;
            }
        }
    }
    bool contains(const Byte* base)const{return !edits.empty() && edits.contains(base);}
    void apply(Byte* dst,const Byte* base,const Byte* src,size_t offset,size_t length)const{
        if(edits.empty() || base!=src)return; // Explicit room mods take precedence.
        auto it=edits.find(base);
        if(it==edits.end())return;
        for(auto c:it->second){
            if(half(base+c.at)!=c.before)continue;
            for(unsigned j=0;j<2;++j)if(c.at+j>=offset && c.at+j-offset<length)
                dst[c.at+j-offset]=Byte(c.after>>(8*j));
        }
    }
};
}
