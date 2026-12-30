// SPDX-License-Identifier: GPL-2.0-or-later
// Compile only the validated, translated Rev 1 compiler input.
#include "../../phone/native.hpp"
#include "../../fresh_bindings.hpp"
#include "../../display_start.hpp"
#include <fstream>
#include <cstring>
#include <string>
#include <vector>
using namespace saria;
using namespace saria::phone;
extern "C" int compileMM(const char* root,const unsigned char* text,size_t bytes) try{
    if(!root || !text || bytes!=5396932)return 0;
    std::vector<U> words(bytes/4);
    std::memcpy(words.data(),text,bytes);
    U literals{};
    GameOptions opts{};
    opts.flat_image=true;
    opts.flat_literal_count=&literals;
    opts.native_import=port::freshLookup;
    opts.uniform_import=port::SetUniforms;
    opts.native_site=port::freshSite;
    opts.redirect_site=port::freshRedirect;
    port::nativeDisplay(words);
    auto module=compile_game(words,opts);
    if(module.offsets.size()!=words.size() || module.offsets.front()==~0u)return 0;
    link_transfers(module,true);
    auto save=[&](const char* name,const auto& data){
        std::ofstream out(std::string(root)+"/"+name,std::ios::binary);
        out.write(reinterpret_cast<const char*>(data.data()),data.size()*4);
        out.close();
        return bool(out);
    };
    return save("entries.bin",module.offsets) && save("arm64.bin",module.words);
}catch(...){return 0;}

// First-run equivalents of offline/assets.decode and port/sound.dsp. The
// Python readers validate the container, offsets and output allocation.
#include <algorithm>
#include <cstdint>
extern "C" int unpackMM(const uint8_t* src,size_t bytes,uint8_t* dst,size_t size){
    uint8_t ring[4096]{};
    size_t out=0, pos=0;
    auto put=[&](uint8_t b){
        ring[(4078+out)&4095]=b;
        dst[out++]=b;
    };
    while(out<size){
        if(pos>=bytes)return 0;
        uint8_t flags=src[pos++];
        for(unsigned bit=0;bit<8 && out<size;++bit){
            if(pos>=bytes)return 0;
            if(flags&(1u<<bit))put(src[pos++]);
            else{
                if(bytes-pos<2)return 0;
                unsigned offset=src[pos]|((src[pos+1]&240)<<4), n=(src[pos+1]&15)+3;
                pos+=2;
                if(n>size-out)return 0;
                for(unsigned i=0;i<n;++i)put(ring[(offset+i)&4095]);
            }
        }
    }
    return pos==bytes;
}

extern "C" int decodeMM(const uint8_t* src,size_t bytes,const uint8_t* state,
                        size_t stateSize,int16_t* dst,size_t frames){
    if(stateSize<38)return 0;
    auto get=[&](unsigned at){return int16_t(state[at]|(state[at+1]<<8));};
    int prev=get(34),older=get(36);
    while(frames){
        size_t n=std::min<size_t>(14,frames),packet=1+(n+1)/2;
        if(bytes<packet || src[0]>=128)return 0;
        unsigned at=(src[0]>>4)*4;
        int a=get(at),b=get(at+2);
        int64_t scale=int64_t(2048)<<(src[0]&15);
        for(unsigned i=0;i<n;++i){
            int value=(src[1+i/2]>>(i%2?0:4))&15;
            if(value>=8)value-=16;
            int64_t sample=(value*scale+int64_t(prev)*a+int64_t(older)*b+1024)>>11;
            older=prev;
            *dst++=prev=int(std::clamp<int64_t>(sample,-32768,32767));
        }
        bytes-=packet;
        src+=packet;
        frames-=n;
    }
    return 1;
}
