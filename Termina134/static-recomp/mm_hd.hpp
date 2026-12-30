// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/frame.hpp"
#include "mm3d/hd_font.h"
#include "mm_digest.hpp"
#include <string_view>
namespace saria::port {
// Cache across game frames, never across sessions. Unrecognized sprites
// keep their original texture. Normalized UVs and glyph advances stay intact.
struct DekText {
    inline static std::atomic<unsigned> scale{4};
    struct Sheet {
        std::vector<U> original;
        std::shared_ptr<const Atlas> atlas;
        unsigned factor{};
    };
    std::array<Sheet,6> known;
    std::array<Sheet,4> menu;
    struct Actions {
        std::vector<U> original;
        int language=-1;
        std::array<std::shared_ptr<const Atlas>,51> tiles{};
    } actions;
    unsigned actionPrompts(Frame&);
    static std::shared_ptr<const Atlas> mapTitle(std::u32string_view name,int width,int height);
    std::shared_ptr<const Atlas> labels(std::span<const U>,unsigned,unsigned);
    std::array<std::vector<U>,12> rejected;
    unsigned cursor{};
    std::shared_ptr<const Atlas> numbers(std::span<const U>,unsigned);
    std::shared_ptr<const Atlas> pressStart(std::span<const U>,unsigned);
    static U morton(U n,U width){
        U x=n%width,y=n/width;
        return (y/8*(width/8)+x/8)*64+(x&1)+((y&1)<<1)+((x&2)<<1)+
               ((y&2)<<2)+((x&4)<<2)+((y&4)<<3);
    }
    static std::vector<uint8_t> encode(std::span<const U> rgba){
        std::vector<uint8_t> out(rgba.size()/2);
        for(unsigned j=0;j<rgba.size();++j){
            const unsigned i=morton(j,256);
            out[i/2]|=(rgba[j]>>28)<<(4*(i&1));
        }
        return out;
    }
    std::shared_ptr<const Atlas> atlas(std::span<const U> pixels,unsigned factor){
        auto same=[&](const auto& v){return v.size()==pixels.size() && !memcmp(v.data(),pixels.data(),pixels.size_bytes());};
        for(auto& s:known)if(s.factor==factor && same(s.original))return s.atlas;
        for(auto& v:rejected)if(same(v))return {};
        if(pixels.size()==128*128){
            if(auto d=numbers(pixels,factor))return d;
            rejected[cursor++%rejected.size()].assign(pixels.begin(),pixels.end());
            return {};
        }
        if(pixels.size()==256*128 && pixels[0]==0xffffffu){
            if(auto d=pressStart(pixels,factor))return d;
        }
        for(U p:pixels)if((p&0xffffff)!=0xffffff || ((p>>24)%17)){
            rejected[cursor++%rejected.size()].assign(pixels.begin(),pixels.end());
            return {};
        }
        auto bytes=encode(pixels);
        int page=MM3D::HDFont::Identify(bytes);
        if(page<0){
            rejected[cursor++%rejected.size()].assign(pixels.begin(),pixels.end());
            return {};
        }
        auto alpha=MM3D::HDFont::MakeAlpha(page,bytes,float(factor));
        if(alpha.size()!=pixels.size()*factor*factor)return {};
        auto data=std::make_shared<Atlas>(alpha.size());
        for(size_t j=0;j<alpha.size();++j)(*data)[j]=0xffffffu|(U(alpha[j])<<24);
        auto& dest=known[page];
        dest.original.assign(pixels.begin(),pixels.end());
        dest.factor=factor;
        return dest.atlas=std::move(data);
    }
    unsigned apply(Frame& f){
        unsigned factor=scale.load();
        if(factor>4)return 0;
        unsigned changed=0,used=0;
        // The v2 title prompt is menu artwork. Install it before optional
        // dialogue atlases so it cannot be evicted by the text budget.
        if(f.startupPrompt){
            U source=~0u,target=0;
            const unsigned artScale=factor?factor:1;
            for(auto& d:f.draws){
                auto& p=d.params;
                if(d.screen || !d.count || p.width!=256 || p.height!=128 ||
                   Wide(p.texel)+256*128>f.pixels.size())continue;
                if(!target){
                    auto input=std::span<const U>(f.pixels.data()+p.texel,256*128);
                    auto& cache=known[5];
                    auto data=cache.factor==artScale && cache.original.size()==input.size() &&
                        !memcmp(cache.original.data(),input.data(),input.size_bytes())
                        ? cache.atlas : pressStart(input,artScale);
                    if(!data || !f.attach(data,256*artScale,128*artScale,target))continue;
                    source=p.texel;
                }
                if(p.texel!=source)continue;
                p.width*=artScale;p.height*=artScale;p.texel=target;++changed;
            }
        }
        // Action prompts belong to the permanent HUD, independently of
        // the optional dialogue font resolution.
        changed+=actionPrompts(f);
        if(!factor)return changed;
        // Priority to header artwork on the four native pause pages. Multiple
        // draws (and separate copies of the world map) share one upload.
        const bool pause=(f.dekPage>=Frame::Gear && f.dekPage<=Frame::Map) ||
                         f.dekPage==Frame::Notebook || f.dekPage==Frame::Schedule;
        if(pause){
            U last[4]={~0u,~0u,~0u,~0u},targets[4]{};
            for(auto& d:f.draws){
                auto& p=d.params;
                if(d.screen || !d.count || (p.flags&1) || Wide(p.texel)+Wide(p.width)*p.height>f.pixels.size())continue;
                unsigned sheet=p.width==512&&p.height==128?0:p.width==128&&p.height==32?1:
                    p.width==128&&p.height==128?2:p.width==512&&p.height==256&&f.dekPage==Frame::Map?3:4;
                if(sheet==4)continue;
                const unsigned k=sheet==3?std::min(2u,factor):factor;
                auto& target=targets[sheet];
                if(last[sheet]!=p.texel){
                    last[sheet]=p.texel;target=0;
                    auto data=labels({f.pixels.data()+p.texel,p.width*p.height},sheet,k);
                    if(data)f.attach(data,p.width*k,p.height*k,target);
                }
                if(target){p.width*=k;p.height*=k;p.texel=target;++changed;}
            }
        }
        struct Entry {U offset,w,h,target;};
        std::array<Entry,32> seen{};
        for(auto& d:f.draws){
            auto& p=d.params;
            if(d.screen || ((p.width!=256 || (p.height!=256 && p.height!=128)) && (p.width!=128 || p.height!=128)) ||
               Wide(p.texel)+p.width*p.height>f.pixels.size() || !d.count)continue;
            unsigned i=0;
            while(i<used && (seen[i].offset!=p.texel || seen[i].h!=p.height || seen[i].w!=p.width))++i;
            if(i==used){
                if(used==seen.size())continue;
                auto& e=seen[used++];
                e={p.texel,p.width,p.height,0};
                auto pixels=std::span<const U>(f.pixels.data()+p.texel,p.width*p.height);
                if(p.width==256 && pixels[0]!=0xffffffu)continue;
                auto data=atlas(pixels,factor);
                // The four fully composed pages already contain all their
                // artwork. Let the dialogue share the remaining space up
                // to attach()'s hard cap instead of dropping its HD glyphs.
                if(!data || (!pause && std::find(f.atlases.begin(),f.atlases.end(),data)==f.atlases.end() && !f.canScaleText(data->size())) ||
                   !f.attach(data,p.width*factor,p.height*factor,e.target))continue;
            }
            if(!seen[i].target)continue;
            p.width*=factor;p.height*=factor;p.texel=seen[i].target;++changed;
        }
        return changed;
    }
};
}
