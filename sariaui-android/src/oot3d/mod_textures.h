// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mod_pack.h"

namespace saria::port {
// Keep the IDs seen by terrain, lighting and gameplay intact. Only relocate
// the GPU copy of a material. The low half of the resident-key space is
// free because original resident IDs always carry preparedTexture.
struct ModTextures {
    const ModPack* pack{};
    struct Entry {const ModPack::Texture* texture; U word;};
    std::unordered_map<U,Entry> active;
    void bind(const ModPack* mods){
        pack=mods && !mods->textures.empty()?mods:nullptr;
        active.clear();
    }
    template<class Requests>
    void request(U image,U w,U h,Wide& total,Wide capacity,Requests& required){
        if(!(image&preparedTexture) || active.contains(image))return;
        U key=image&~preparedTexture;
        auto it=pack->textures.find(key);
        if(it==pack->textures.end())return;
        auto& t=it->second;
        // Keep native rendering when this frame has no cache headroom.
        if(w!=t.w || h!=t.h || total+t.bytes>capacity)return;
        total+=t.bytes;
        active.emplace(image,Entry{&t,0});
        required.emplace(key,t.bytes);
    }
    template<class Cache>
    void resolve(const Cache& cache){
        for(auto& [image,e]:active)e.word=cache.at(image&~preparedTexture).word;
    }
    const Entry* find(U image,U w,U h)const{
        auto it=active.find(image);
        if(it==active.end() || it->second.texture->w!=w || it->second.texture->h!=h)return nullptr;
        return &it->second;
    }
    bool primary(Draw::Constants& p)const{
        if(!pack || !(p.flags&materialFlag))return false;
        const auto* e=find(p.texel,p.width&65535,p.height&65535);
        if(!e)return false;
        const auto& t=*e->texture;
        p.texel=e->word;
        p.width=(p.width&0xffff0000u)|(t.w*t.scale);
        p.height=(p.height&0xffff0000u)|(t.h*t.scale);
        return true;
    }
    bool layer(const Draw& d,U i,const U* original,unsigned char* gpu,U at,U mip)const{
        auto* src=original+at;
        const auto& p=d.params;
        const auto* e=i?find(src[0],src[1],src[2]):find(p.texel,p.width,p.height);
        if(!e)return false;
        const auto& t=*e->texture;
        U w=t.w*t.scale,h=t.h*t.scale;
        const U params[]={e->word,w,h,src[3]};
        std::memcpy(gpu+4*at,params,sizeof(params));
        U levels=0;
        while(levels<3 && (w>>(levels+1)) && (h>>(levels+1)))++levels;
        const U chain[]={e->word+w*h,t.bytes/4-w*h,levels|256u,0};
        std::memcpy(gpu+4*mip,chain,sizeof(chain));
        return true;
    }
};
}
