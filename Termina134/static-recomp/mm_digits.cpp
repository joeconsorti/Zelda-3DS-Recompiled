// SPDX-License-Identifier: GPL-2.0-or-later
// Numeric sheet adapter for DekUI v2 CounterFont::PaintArtwork. The port
// stores pixels in top-down order and already decoded the IA4/RGB5A1 tiles.
#include "mm_hd.hpp"
namespace saria::port {
std::shared_ptr<const Atlas> DekText::pressStart(std::span<const U> rgba,unsigned factor){
    // ETC1A4 is already decoded by this stage. Match the entire decoded
    // English MenuStartup, never another 256x128 sprite or another locale.
    if(dekDigest({reinterpret_cast<const uint8_t*>(rgba.data()),rgba.size_bytes()})!=
       "97f631238f11e06574998fedccbd7d4a0ec42d84ceb562ec7315708a024c6832")return {};
    #include "dek_press.inc"
    using namespace MM3D::HDFont;
    static_assert(sizeof(ink)==2*208*64*Scale*Scale+1);
    const unsigned width=256*factor;
    auto data=std::make_shared<Atlas>(rgba.size()*factor*factor);
    for(unsigned y=0;y<128*factor;++y)for(unsigned x=0;x<width;++x)
        (*data)[y*width+x]=rgba[(y/factor)*256+x/factor];
    CopyInk({ink,sizeof(ink)-1},208*Scale,64*Scale,float(factor),
            reinterpret_cast<uint8_t*>(data->data()),4*width);
    auto& dest=known[5];
    dest.original.assign(rgba.begin(),rgba.end());dest.factor=factor;
    return dest.atlas=std::move(data);
}
std::shared_ptr<const Atlas> DekText::numbers(std::span<const U> rgba,unsigned factor){
    using namespace MM3D::HDFont;
    #include "dek_digits.inc"
    for(unsigned page=0;page<2;++page){
        std::vector<uint8_t> tiled(rgba.size()*(1+page));
        bool valid=true;
        for(U n=0;n<rgba.size();++n){
            U p=rgba[n],r=p&255,g=(p>>8)&255,b=(p>>16)&255,a=p>>24;
            U i=morton(n,128);
            if(!page){
                if(r!=g || g!=b || r%17 || a%17){valid=false;break;}
                tiled[i]=(r&240)|(a>>4);
            }else{
                if(a!=0 && a!=255){valid=false;break;}
                U pixel=(r>>3)<<11|(g>>3)<<6|(b>>3)<<1|(a>>7);
                tiled[2*i]=uint8_t(pixel);tiled[2*i+1]=uint8_t(pixel>>8);
            }
        }
        if(!valid || dekDigest(tiled)!=ids[page])continue;
        unsigned width=128*factor;
        auto data=std::make_shared<Atlas>(width*width);
        for(U y=0;y<width;++y)for(U x=0;x<width;++x)
            (*data)[y*width+x]=rgba[y/factor*128+x/factor];
        for(auto& cell:cells){
            auto [type,x,y,w,h,start]=cell;
            if(page!=type)continue;
            const auto* src=ink+start;
            unsigned count=w*h*Scale*Scale;
            std::vector<uint8_t> glyph;
            if(!page){
                std::vector<uint8_t> face(count),coverage(count);
                for(U i=0;i<count;++i)face[i]=src[2*i+1];
                StrokeGlyph(face,w*Scale,coverage,BaseStrokeRadius+1);
                glyph.resize(2*count);
                for(U i=0;i<count;++i){
                    U a=coverage[i];
                    glyph[2*i]=a?(255u*face[i]+a/2)/a:0;
                    glyph[2*i+1]=a;
                }
                src=glyph.data();
            }
            CopyInk({src,count*2},w*Scale,h*Scale,float(factor),
                reinterpret_cast<uint8_t*>(data->data()+(y*width+x)*factor),4*width,x,y);
        }
        auto& dest=known[3+page];
        dest.original.assign(rgba.begin(),rgba.end());
        dest.factor=factor;
        return dest.atlas=std::move(data);
    }
    return {};
}
}

namespace saria::port {
std::shared_ptr<const Atlas> DekText::labels(std::span<const U> rgba,unsigned sheet,unsigned factor){
    using namespace MM3D::HDFont;
    // Only touch verified English sheets. The same size is used for many
    // unrelated icons and debug overlays. Cache by unmodified source pixels.
    static constexpr const char* ids[]={
        "cb6e4cf5c8b7509b0777718563090b8e5a8975d009949d86f06284e7246e2157",
        "ebf0ff38556173950f2ae070fd06d7611c7b42caa266273047e29596cb9ae3a8",
        "2120850091437ac166ecb68fd0dbad1d6890fe0663401e9aa72b225b130d9f96",
        "de731ce096a0a4242c2f9801ef4026f8c6ce8c2cec2e2802f04668f353c1f4a1"
    };
    auto& dest=menu[sheet];
    if(dest.factor==factor && dest.original.size()==rgba.size() &&
       !memcmp(dest.original.data(),rgba.data(),rgba.size_bytes()))return dest.atlas;
    if(dekDigest({reinterpret_cast<const uint8_t*>(rgba.data()),rgba.size_bytes()})!=ids[sheet])return {};
    #include "dek_labels.inc"
    const unsigned stride=(sheet==1||sheet==2)?128:512;
    const unsigned width=stride*factor;
    auto data=std::make_shared<Atlas>(rgba.size()*factor*factor);
    // Preserve the ordinary HD digits in the shared clock sheet.
    auto base=sheet==2?numbers(rgba,factor):nullptr;
    if(base)*data=*base;
    else for(unsigned y=0;y<rgba.size()/stride*factor;++y)for(unsigned x=0;x<width;++x)
        (*data)[y*width+x]=rgba[(y/factor)*stride+x/factor];
    for(auto& region:regions){
        auto [type,x,y,w,h,start]=region;
        if(sheet!=type)continue;
        CopyInk({art+start,w*h*Scale*Scale*2},w*Scale,h*Scale,float(factor),
            reinterpret_cast<uint8_t*>(data->data()+(y*width+x)*factor),4*width,x,y);
    }
    dest.original.assign(rgba.begin(),rgba.end());dest.factor=factor;
    return dest.atlas=std::move(data);
}
}

namespace saria::port {
// These prompts share a 512x256 texture with hearts, clocks, and button
// plates. Keep the plates at their native UVs and upload only live words.
unsigned DekText::actionPrompts(Frame& f){
    #include "dek_actions.inc"
    using namespace MM3D::HDFont;
    static constexpr const char* sheets[]={
        "872a92a6c60c6f2d7a49b514b85367269b4fc72b73f0bf355cb9fe0d7adb03e4",
        "06f05d128552fd4bcf48b1f4afb3b2f2f163c9f54af4c0a273cd148b0e6fd6cf",
        "feb2e959b7ba59a8956361d4fee04c0f06c949d7d7f842ff4f0ffa0e7953ea46"
    };
    constexpr unsigned cells=51;
    static_assert(std::size(regions)==cells*std::size(sheets));
    U last=~0u,changed=0;
    for(size_t i=0;i<f.draws.size();++i){
        const Draw original=f.draws[i];
        const auto& p=original.params;
        if(p.width!=512 || p.height!=256 || original.screen || p.flags!=2 ||
           original.mesh || original.count%6 || Wide(original.first)+original.count>f.vertices.size() ||
           Wide(p.texel)+512*256>f.pixels.size())continue;
        for(U j=0;j<original.count;j+=6){
            const Vertex* v=&f.vertices[original.first+j];
            float x=512,y=256,r=0,b=0;
            for(unsigned k=0;k<6;++k){
                const float u=v[k].uv[0]*512,t=256-v[k].uv[1]*256;
                x=std::min(x,u);r=std::max(r,u);y=std::min(y,t);b=std::max(b,t);
            }
            if(r-x<14 || r-x>64.02f || b-y<14 || b-y>18.02f)continue;
            unsigned cell=0;
            for(;cell<cells;++cell){
                auto [lang,l,top,w,h,start]=regions[cell];
                // B's numbers include two transparent rows above the glyph.
                const bool number=cell>=38 && cell<46;
                if(std::abs(x-l)<.52f && std::abs(r-l-w)<.52f &&
                   (std::abs(y-top)<.52f || (number && std::abs(y-238)<.52f)) &&
                   std::abs(b-top-h)<.52f)break;
            }
            if(cell==cells)continue;
            if(last!=p.texel){
                last=p.texel;
                std::span<const U> src{f.pixels.data()+last,512*256};
                if(actions.original.size()!=src.size() ||
                   std::memcmp(src.data(),actions.original.data(),src.size_bytes())){
                    auto digest=dekDigest({reinterpret_cast<const uint8_t*>(src.data()),src.size_bytes()});
                    actions.original.assign(src.begin(),src.end());
                    actions.language=-1;
                    for(int lang=0;lang<3;++lang)if(digest==sheets[lang])actions.language=lang;
                    actions.tiles.fill(nullptr);
                }
            }
            if(actions.language<0)break;
            auto [lang,l,top,w,h,start]=regions[actions.language*cells+cell];
            const U pad=cell>=38 && cell<46?2:0;
            const U width=w*Scale,height=(h+pad)*Scale;
            auto& art=actions.tiles[cell];
            if(!art){
                auto tile=std::make_shared<Atlas>(width*height);
                CopyInk({ink+start,w*h*Scale*Scale*2},width,h*Scale,Scale,
                        reinterpret_cast<uint8_t*>(tile->data()+pad*Scale*width),4*width);
                art=std::move(tile);
            }
            Draw prompt=original;
            prompt.params.width=width;prompt.params.height=height;
            if(f.vertices.size()+f.sharedVertices+6>1048576 || !f.attach(art,prompt.params))continue;
            // A single batch may contain a blank plate, a verb and a counter.
            // Preserve submission order and leave shared vertices untouched.
            std::array<Vertex,6> verts;
            std::copy_n(v,6,verts.begin());
            for(auto& a:verts){
                a.uv[0]=(a.uv[0]*512-l)/w;
                a.uv[1]=(a.uv[1]*256-(256-top-h))/(h+pad);
            }
            prompt.first=U(f.vertices.size());prompt.count=6;
            f.vertices.insert(f.vertices.end(),verts.begin(),verts.end());
            auto& prefix=f.draws[i];
            prefix.count=original.first+j-prefix.first;
            if(prefix.count){
                ++i;f.draws.insert(f.draws.begin()+i,prompt);
            }else prefix=prompt;
            if(j+6<original.count){
                Draw tail=original;
                tail.first+=j+6;tail.count-=j+6;
                ++i;f.draws.insert(f.draws.begin()+i,tail);
            }
            ++changed;
        }
    }
    return changed;
}
}

// Use the same RocknRoll One face as the map header, with its own
// advances and kerning instead of the source font's bitmap rectangles.
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <imstb_truetype.h>

namespace saria::port {
std::shared_ptr<const Atlas> DekText::mapTitle(std::u32string_view name,int width,int height){
    auto bytes=MM3D::HDFont::RocknRollData();
    stbtt_fontinfo font{};
    if(bytes.empty() || name.empty() || !stbtt_InitFont(&font,bytes.data(),0))return {};
    struct Letter {int glyph,x;};
    std::vector<Letter> line;
    int pen=0,prev=0;
    for(char32_t c:name){
        int g=stbtt_FindGlyphIndex(&font,c);
        if(!g)return {};
        int advance;
        stbtt_GetGlyphHMetrics(&font,g,&advance,nullptr);
        if(prev)pen+=stbtt_GetGlyphKernAdvance(&font,prev,g);
        line.push_back({g,pen});
        pen+=advance;
        prev=g;
    }
    if(pen<=0)return {};
    float scale=std::min(stbtt_ScaleForMappingEmToPixels(&font,62),float(width-24)/pen);
    int cap=0;
    stbtt_GetCodepointBox(&font,'H',nullptr,nullptr,nullptr,&cap);
    int baseline=std::lround((height+cap*scale)*.5f);
    std::vector<unsigned char> mask(width*height);
    for(auto [g,x]:line){
        float origin=(width-pen*scale)*.5f+x*scale;
        int px=int(origin),l,t,r,b;
        stbtt_GetGlyphBitmapBoxSubpixel(&font,g,scale,scale,origin-px,0,&l,&t,&r,&b);
        if(r<=l || b<=t)continue;
        std::vector<unsigned char> ink((r-l)*(b-t));
        stbtt_MakeGlyphBitmapSubpixel(&font,ink.data(),r-l,b-t,r-l,scale,scale,origin-px,0,g);
        for(int y=t;y<b;++y)for(int j=l;j<r;++j){
            int row=baseline+y,col=px+j;
            if(row<0 || row>=height || col<0 || col>=width)continue;
            auto& a=mask[row*width+col];
            a=std::max(a,ink[(y-t)*(r-l)+j-l]);
        }
    }
    // A short drop shadow keeps the strokes clear without a thick outline.
    auto out=std::make_shared<Atlas>(mask.size());
    for(size_t i=0;i<mask.size();++i){
        U face=mask[i],shade=i>=U(width*4)?mask[i-width*4]*(255-face)*3/(255*4):0;
        U alpha=face+shade;
        auto ch=[&](U light,U dark){return alpha?(face*light+shade*dark)/alpha:light;};
        (*out)[i]=ch(255,22)|(ch(239,10)<<8)|(ch(210,6)<<16)|(alpha<<24);
    }
    return out;
}
}
