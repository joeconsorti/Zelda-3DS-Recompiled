// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm_lights.hpp"
#include "mm_colors.hpp"
#include "mm_scene_stream.hpp"
#include "mm_fog.hpp"
#include "mm_view.hpp"
#include "port/materials.hpp"
#include "port/pixels.hpp"
#include "port/memory.hpp"
#include "offline/assets.hpp"
#include <bit>
#include <unordered_map>

#ifdef _WIN32
#include "mm_pixel_cache.hpp"
#endif
namespace saria::port {
// CMB10 uses separate selection, shape and palette calls. The visible
// primitive is submitted from 5e9484, not during construction at 5ea1c8.
// The MM adapter owns no presentation resources. Output uses the same Frame,
// immutable Geometry and Vulkan Device as Saria's renderer.
struct MmScene {
#ifdef _WIN32
    MmPixelCache livePixels;
#endif
    MmFog fog;
    MmView view;
    bool sampledView{};
    struct Header {Wide signature; U offset,size;};
    using Primitive=MmPrimitive;
    using Texture=MmTexture;
    static_assert(sizeof(Header)==16 && sizeof(Primitive)==16 && sizeof(Texture)==12);
    const Header* models{};
    const Primitive* shapes{};
    const Texture* images{};
    U modelCount{},shapeCount{},imageCount{},payloadEnd{};
    Assets original{},compiled{};
    void* recoveryOwner{};
    void (*recovered)(void*,const char*,U,U){};
    const char* failure="";
    // Only match unique, precompiled stage fingerprints within this CMB10 record.
    MaterialEntry remap(const Memory& ram,const Header& hdr,U cmb,U mat){
        Wide begin=ram.get(cmb+44),end=ram.get(cmb+48);
        if(begin+12>end || end>hdr.size || Wide(cmb)+end>UINT32_MAX)return {};
        Wide table=begin+12+364ull*ram.get(cmb+U(begin)+8);
        if(table>end || (end-table)%40)return {};
        U n=ram.get(mat+0x120);
        if(!n || n>6)return {};
        for(U i=0;i<n;++i)
            if((ram.get(mat+0x124+2*i)&65535)>=(end-table)/40)return {};
        return copiedMaterial(ram,mat,cmb+U(table));
    }
    // Decode only if the immutable source and the live descriptor agree.
    bool recoverImage(Frame& frame,const Memory& ram,const Header& hdr,U cmb,U info,U& offset){
        if(!original.data || info<cmb || Wide(info-cmb)+36>hdr.size ||
           Wide(hdr.offset)+hdr.size>original.bytes || hdr.size<76 || !ram.at(info,36))return false;
        const auto* base=original.data+hdr.offset;
        if(memcmp(base+(info-cmb),ram.at(info,36),20))return false;
        U plane;memcpy(&plane,base+68,4);
        const Wide pos=Wide(plane)+ram.get(info+16);
        const U dims=ram.get(info+8),w=dims&65535,h=dims>>16,fmt=ram.get(info+12);
        const U bytes=textureBytes(w,h,fmt);
        if(!bytes || !plane || bytes>ram.get(info) || pos+ram.get(info)>hdr.size ||
            frame.pixels.size()+w*h>4194304)return false;
        offset=U(frame.pixels.size());frame.pixels.resize(offset+w*h);
        expandPixels(base+pos,w,h,fmt,reinterpret_cast<unsigned char*>(frame.pixels.data()+offset));
        return true;
    }
    std::unordered_map<U,std::shared_ptr<const Geometry>> cache;
    std::deque<U> order;
    std::unique_ptr<SceneStream> stream;
    void trim(){
        cache.clear();order.clear();
#ifdef _WIN32
        livePixels.clear();
#endif
        if(stream)stream->trim();
    }
    bool fail(const char* s){failure=s;return false;}
    bool open(Assets pack,Assets scene){
        if(!pack.data || !scene.data || scene.bytes<32 || memcmp(scene.data,"MM10GPU1",8))return fail("missing MM scene");
        U fields[6];memcpy(fields,scene.data+8,24);
        const auto [total,end,n,g,t,bytes]=fields;
        if(total!=scene.bytes || end<32 || (end&3) || bytes!=pack.bytes ||
           end+Wide(n)*16+Wide(g)*16+Wide(t)*12!=total)return fail("invalid MM scene");
        // Packed files align entries to four bytes. Read the hash through
        // memcpy on targets that require 64-bit alignment.
        if(end%alignof(Header))return fail("misaligned header table");
        original=pack;compiled=scene;payloadEnd=end;
        models=reinterpret_cast<const Header*>(scene.data+end);
        shapes=reinterpret_cast<const Primitive*>(models+n);
        images=reinterpret_cast<const Texture*>(shapes+g);
        modelCount=n;shapeCount=g;imageCount=t;
        stream.reset();trim();
        return true;
    }
    void begin(Frame& frame){
#ifdef ZELDA_LOCAL_RENDERER
        const auto& lut=zelda::renderer::lighting;
#else
        static constexpr U lut[]={
#include "mm_curves.inc"
        };
#endif
        fog.last=0;
        sampledView=false;
        frame.clear();frame.glowRequested=false;
        frame.pixels.assign(std::begin(lut),std::end(lut));
        failure="";
    }
    const Header* resolve(const Memory& ram,U cmb)const{
        const auto* source=ram.at(cmb,76);
        if(!source || !models)return nullptr;
        const Wide sig=hashMaterial(14695981039346656037ull,source,76);
        auto it=std::lower_bound(models,models+modelCount,sig,[](const Header& h,Wide k){return h.signature<k;});
        for(;it!=models+modelCount && it->signature==sig;++it){
            if(it->size<76 || Wide(it->offset)+it->size>original.bytes)continue;
            const auto* file=original.data+it->offset;
            if(memcmp(file,source,76))continue;
            if((it!=models && it[-1].signature==sig) || (it+1!=models+modelCount && it[1].signature==sig)){
                if(!ram.at(cmb,it->size) || memcmp(file,source,it->size))continue;
            }
            return it;
        }
        return nullptr;
    }
    template<class T> static const T* find(const T* rows,U n,U key){
        auto it=std::lower_bound(rows,rows+n,key,[](const T& a,U k){return a.offset<k;});
        return it!=rows+n && it->offset==key?it:nullptr;
    }
    std::shared_ptr<const Geometry> geometry(const Primitive& p){
        if(auto it=cache.find(p.offset);it!=cache.end())return it->second;
        auto g=stream?stream->take(p.offset):nullptr;
        if(!g)g=SceneStream::decode(compiled.data,payloadEnd,p);
        if(!g)return {};
        // Retire one entry at a time. Clearing every mesh at 1024 entries
        // caused a second burst of copies for geometry still on screen.
        if(cache.size()>=1024){cache.erase(order.front());order.pop_front();}
        order.push_back(p.offset);
        cache.emplace(p.offset,g);
        return g;
    }
    static void uv(const unsigned char* source,float dest[3][4]){
        float uv[5];memcpy(uv,source+4,20);
        float s=std::sin(uv[4]),c=std::cos(uv[4]);
        const float m[12]={uv[0]*c,-uv[0]*s,0,uv[0]*(.5f*s-.5f*c+.5f-uv[2]),
                           uv[1]*s,uv[1]*c,0,uv[1]*(-.5f*s-.5f*c+.5f-uv[3]),0,0,1,0};
        memcpy(dest,m,48);
    }
    U animationReads{};
    bool bind(const Memory& ram,Frame& frame,const Header& hdr,U cmb,U mat,U live,U mask,Draw& d,MaterialData& data){
        if(mat<cmb || Wide(mat-cmb)+364>hdr.size || !ram.at(mat,364))return fail("material range");
        auto entry=materialFor(hdr.offset+mat-cmb);
        if(!entry.program || entry.pipeline>=materialBaseCount){
            entry=remap(ram,hdr,cmb,mat);
            if(!entry.program || entry.pipeline>=materialBaseCount)return fail("uncompiled material");
            if(recovered)recovered(recoveryOwner,"material remapped",hdr.offset+(mat-cmb),entry.program);
        }
        const U alpha=ram.get(mat+0x130),polygon=ram.get(mat+4);
        d.mode=SceneMode(SceneModes+entry.pipeline);
        d.sampling=(alpha>>8)&255;
        data.program=entry.program;
        data.alpha=(alpha&255)?(alpha>>16)&7:7;
        const U light=entry.lighting;
        data.fragment=(ram.get(mat)&1)|(((light>>7)&7)<<1)|(mask&8?0:0x100)|
                      ((light&127)<<9)|((light>>10&7)<<4)|((light>>14&1)<<7);
        if(polygon&0xff00)data.fragment|=polygon&0xffff0000;
        data.blendAlpha=ram.get(mat+0x158);
        // 5e679c loads renderer->materialState->rows + 4 + 384*slot.
        // The six animated RGBA constants are at row+0xc4. CMB values
        // are initializers only, including opacity for emissive passes.
        memcpy(data.colors,ram.at(live+0xc4,24),24);
        data.emission=ram.get(mat+0xa0);data.specular=ram.get(mat+0xac);
        for(U i=0;i<4;i++){
            data.diffuse[i]=float(*ram.at(mat+0xa4+i,1))/255.f;
            data.ambient[i]=float(*ram.at(mat+0xa8+i,1))/255.f;
        }
        const U tex=cmb+ram.get(cmb+48),layers=ram.get(mat+8);
        if(layers>3 || !ram.at(tex,12))return fail("texture table");
        for(U slot=0;slot<layers;slot++){
            const U sampler=live+0x12c+24*slot,idx=ram.get(sampler)&65535;
            if(idx==65535)continue;
            // Pattern animation (eyes, facial expressions) selects an image
            // from the runtime descriptor bank, outside the base CMB.
            const U bank=ram.get(live+0x178),entries=ram.get(live+0x174);
            const bool animated=!slot && bank && entries && idx<entries && entries<=65535;
            if(!animated && idx>=ram.get(tex+8))return fail("texture index");
            const U info=tex+12+36*idx;
            const Texture* image=find(images,imageCount,hdr.offset+info-cmb);
            if(!animated && !ram.at(info,36))return fail("texture descriptor");
            bool decoded=false;
            auto& layer=data.layers[slot];
            const U filters=ram.get(sampler+4),wrap=ram.get(sampler+8),dims=ram.get(info+8);
            auto axis=[](U m){return m==0x8370?1u:m==0x812f?2u:m==0x812d?3u:0u;};
            layer.sampling=axis(wrap&65535)<<8|axis(wrap>>16)<<10;
            if(filters>>16==0x2601)layer.sampling|=linearFilter;
            if(animated){
                const U desc=ram.get(bank+4*idx);
                if(!ram.at(desc,36) || ram.get(desc)!=0xde1)return fail("pattern descriptor");
                U format=ram.get(desc+8)|(ram.get(desc+12)<<16);
                U size=ram.get(desc+16),ptr=ram.get(desc+20);
                layer.width=size&65535;layer.height=size>>16;
                const U bytes=textureBytes(layer.width,layer.height,format);
                auto* src=ram.at(ptr,bytes);
                if(!bytes || bytes>ram.get(desc+24) || !src)return fail("pattern image");
                U len=layer.width*layer.height;
                if(frame.pixels.size()+len>4194304)return fail("pattern budget");
                layer.image=frame.pixels.size();frame.pixels.resize(layer.image+len);
#ifdef _WIN32
                livePixels.expand(ptr,src,layer.width,layer.height,format,frame.pixels.data()+layer.image);
#else
                expandPixels(src,layer.width,layer.height,format,reinterpret_cast<unsigned char*>(frame.pixels.data()+layer.image));
#endif
                data.formats[slot]=format;
                ++animationReads;
            }else{
                layer.width=dims&65535;layer.height=dims>>16;
                if(!image || Wide(image->location)+4ull*image->words>payloadEnd ||
                   layer.width*layer.height>image->words){
                    if(!recoverImage(frame,ram,hdr,cmb,info,layer.image))return fail("texture payload");
                    decoded=true;
                    if(recovered)recovered(recoveryOwner,"decoded source plane",hdr.offset+(info-cmb),dims);
                }else layer.image=preparedTexture|(image->location/4);
                data.formats[slot]=ram.get(info+12);
            }
            const U words=layer.width*layer.height;
            if(!words || (!animated && !decoded && words>image->words))return fail("texture size");
            if(!slot){
                d.sampling|=layer.sampling;
                if(luminanceMask(ram,mat,data.formats[slot]))d.sampling|=1u<<12;
                d.params.texel=layer.image;d.params.width=layer.width;d.params.height=layer.height;
            }
            const U x=live+0xe0+24*slot,transform=ram.get(x);
            layer.sampling|=((transform&255)<<16)|((transform>>16)<<24);
            uv(ram.at(x,24),layer.matrix);
            const U filter=filters&65535;
            if(!animated && !decoded && filter>=0x2700 && filter<=0x2703 && image->words>words){
                U n=0,length=0;
                while(n<3 && (words>>(2*n+2))<=image->words-words-length){
                    U size=words>>(2*n+2);
                    if(!size)break;
                    length+=size;++n;
                }
                if(n)data.mips[slot]={layer.image+words,length,n|((filter&2)?256u:0u)|((filter&1)?0u:512u),ram.get(sampler+16)};
            }
        }
        return true;
    }
    // A reflection can share its mesh, material and camera with the normal
    // pass. The MM SDK embeds the mirror in the pose. Select the opposite
    // winding baked by the offline material compiler for this draw alone.
    static bool poseWinding(Draw& d){
        auto slot=U(d.mode)-SceneModes;
        if(slot>=materialCount)return false;
        auto state=materialStates[slot];
        if(!state.cull)return true;
        const auto& m=d.params.model;
        float det=m[0][0]*(m[1][1]*m[2][2]-m[1][2]*m[2][1])
                 -m[0][1]*(m[1][0]*m[2][2]-m[1][2]*m[2][0])
                 +m[0][2]*(m[1][0]*m[2][1]-m[1][1]*m[2][0]);
        if(det>=0)return true;
        state.cull=state.cull==1?2:1;
        for(U i=0;i<materialBaseCount;++i)if(materialStates[i]==state){
            d.mode=SceneMode(SceneModes+i);
            return true;
        }
        return false;
    }
    bool submit(const Memory& ram,Frame& frame,U renderer,U mesh,U group,const float (*uniforms)[4]){
        if(!ram.at(mesh,12) || !ram.at(renderer,24))return fail("mesh binding");
        U desc=ram.get(mesh),tab=ram.get(mesh+4),materials=ram.get(mesh+8);
        if(!ram.at(desc,4)||!ram.at(tab,8)||!ram.at(materials,16))return fail("mesh descriptor");
        U shapeId=ram.get(desc)&65535,materialId=*ram.at(desc+2,1);
        U list=ram.get(tab),ptr=ram.get(tab+4);
        U shape=list+(ram.get(ptr+shapeId*2)&65535);
        U owner=ram.get(materials+12),cmb=ram.get(owner+4);
        auto* hdr=resolve(ram,cmb);
        if(!hdr)return fail("model origin");
        if(!ram.at(shape,292)||ram.get(shape)!=0x64706573 || group>=(ram.get(shape+8)&65535))
            return fail("shape group");
        U mask=ram.get(shape+8)>>16;
        U prms=shape+(ram.get(shape+292+group*2)&65535);
        if(!ram.at(prms,22)||ram.get(prms)!=0x736d7270 || ram.get(prms+8)!=1)
            return fail("invalid group");
        U prim=prms+(ram.get(prms+20)&65535);
        if(prim<cmb || Wide(prim-cmb)+24>hdr->size || ram.get(prim)!=0x206d7270 || ram.get(prim+8)!=1)
            return fail("invalid primitive");
        const auto* p=find(shapes,shapeCount,hdr->offset+prim-cmb+16);
        if(!p || p->indices!=(ram.get(prim+20)&65535))return fail("geometry index");
        auto g=geometry(*p);
        if(!g)return fail("geometry payload");
        Draw d{};
        d.mesh=frame.attachMesh(g);
        if(!d.mesh)return fail("geometry budget");
        d.marker=mesh;
        d.vertexCount=p->vertices;d.count=p->indices;
        d.bones=(mask&128)?ram.get(prms+12)>>16:0;
        if(d.bones>20 || ((mask&128) && !d.bones))return fail("bone count");
        memcpy(d.params.projection,uniforms,64);
        memcpy(d.params.model,uniforms+20,48);
        MaterialData data{};
        U material=ram.get(ram.get(materials+8)+12*materialId);
        const U controller=ram.get(renderer+12);
        if(!ram.at(controller,8))return fail("animation controller");
        const U rows=ram.get(controller+4);
        if(!rows || materialId>=ram.get(ram.get(materials)+8))return fail("animation slot");
        const U live=rows+4+0x180*materialId;
        if(!ram.at(live,0x180))return fail("animation row");
        if(!bind(ram,frame,*hdr,cmb,material,live,mask,d,data))return false;
        if(!poseWinding(d))return fail("missing winding variant");
        MmColors::soaring(d,data);
        MmColors::forest(d,data);
        memcpy(data.camera,uniforms+4,48);
        memcpy(data.view,uniforms+76,48);
        // OoT supplies eye-to-world in rows 76..78. MM leaves these zero
        // for the main camera. Keep explicit transforms on secondary passes.
        if(d.params.projection[3][2]<-.25f){
            if(!sampledView){view.capture(ram);sampledView=true;}
            static constexpr float empty[3][4]{};
            if(view.ready && !memcmp(data.view,empty,sizeof empty))
                memcpy(data.view,view.world,sizeof view.world);
        }
        const U state=ram.get(renderer+16);
        if(!ram.at(state,0x4e4))return fail("light environment");
        // The SDK stores the eye-space vector, ambient and diffuse color
        // in each 0x118-byte light, with global ambient outside the array.
        // Pack both kinds into the existing three-row Saria record.
        // MM checks both the material and the environment at 5e6718.
        if(*ram.at(material+2,1) && *ram.at(state+5,1) &&
           !fog.capture(ram,frame,ram.get(state+0x68),data.fog))return fail("mesh fog");
        const U enabled=ram.get(state+0x6c)&15;
        U active=0;
        float extra[3][4]{};
        for(U i=0;i<4;++i){
            if(!(enabled&(1u<<i)))continue;
            const U light=state+0x118*i;
            float (*rows)[4]=active==3?extra:data.lights+3*active;
            packLight(ram.at(light+0x70,0x118),rows);
            if(!active)for(U j=0;j<3;++j)
                rows[2][j]+=std::bit_cast<float>(ram.get(state+0x4d0+4*j));
            ++active;
        }
        if(active==4){
            data.alpha|=256;
            auto at=frame.pixels.size();
            frame.pixels.resize(at+12);
            memcpy(frame.pixels.data()+at,extra,sizeof(extra));
        }
        const bool lit=(mask&2) && (ram.get(material)&0xff00)==0x100;
        // CMB10's diffuse RGB at +0xa4 has a padding byte. For unlit
        // shapes without a color attribute the vertex tint supplies alpha.
        // The texture and animated combiner constants still control opacity.
        if(!lit && !(mask&8)){
            data.diffuse[3]=uniforms[9][3];
            MmColors::pickup(data,ram.at(live,0x180));
        }
        const U start=frame.pixels.size();
        d.palette=start+materialWords+(lit?lightWords:0);
        if(d.palette>=paletteMask)return fail("pose budget");
        frame.pixels.resize(d.palette+12*d.bones);
        auto* out=frame.pixels.data()+start;
        memcpy(out,&data,sizeof(data));
        if(lit){
            memcpy(out+materialWords,data.diffuse,16);
            memcpy(out+materialWords+4,data.ambient,16);
            memcpy(out+materialWords+8,data.lights,144);
        }
        if(d.bones)memcpy(frame.pixels.data()+d.palette,uniforms+20,48*d.bones);
        d.params.flags=1|materialFlag|((d.palette+1)<<2)|(d.bones?0:rigidLightFlag)|
            (lit?litFlag:0)|(lit && (mask&8)?colorFlag:0);
        frame.draws.push_back(d);
        return true;
    }
};
}
