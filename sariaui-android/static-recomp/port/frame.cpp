// SPDX-License-Identifier: GPL-2.0-or-later
#include "platform.hpp"
#include "oot3d/hud_routing.h"
#include "oot3d/hd_font.h"
#include "oot3d/dpad_assets.h"
#include "plus_pointer.hpp"

#include "oot3d/atlas_seams.h"
#include "pixels.hpp"
#include "materials.hpp"
#include "fairy_ocarina.hpp"
#include "../../src/oot3d/directional_shadow.h"
#include <cmath>
#include <string_view>
namespace saria::port {
#ifndef __ANDROID__
// Host-only totals for verifying the offline directory during boot tests.
Wide modelHits{},modelRequests{},textureHits{},textureRequests{},geometryHits{};
#endif
namespace {
// For GL mip filters the low bit selects linear filtering within
// each level and bit 1 selects interpolation between levels.
bool usesMips(U filter){return filter>=0x2700 && filter<=0x2703;}
U mipMode(U filter,U levels){
    return (levels-1)|((filter&2)?0x100u:0u)|((filter&1)?0u:0x200u);
}
// SariaUI+ identifies native letters from their exact QBF cells. Work on
// cache misses only. Preserve the 3DS UVs and draw metrics at either scale.
std::shared_ptr<Atlas> fontImage(const unsigned char* src,U w,U h,U fmt,Wide hash,U scale){
    using namespace OOT3D::HDFont;
    std::vector<unsigned char> rebuilt;
    std::shared_ptr<const std::vector<unsigned char>> prompt;
    if(fmt==0x14016752){
        prompt=FindTextAtlas(w,h,0,hash);
        if(!prompt)return {};
    }else{
        const bool system=fmt==0x67606758;
        if(!system && fmt!=0x14016757 && fmt!=0x67616757)return {};
        if(w>512 || h>512)return {};
        std::vector<unsigned char> ink(w*h);
        for(U y=0;y<h;++y)for(U x=0;x<w;++x){
            const U i=((y/8)*(w/8)+x/8)*64+(OOT3D::DPad::Tiled(x,y)&63);
            ink[(h-1-y)*w+x]=system?src[i]:sample(src,i,fmt)>>24;
        }
        rebuilt=system?RedrawSystem(ink,w,h):Redraw(ink,w,h);
        if(rebuilt.empty())return {};
    }
    const auto& bytes=prompt?*prompt:rebuilt;
    if(bytes.size()!=size_t(w)*h*Scale*Scale*4)return {};
    auto result=std::make_shared<Atlas>(w*h*scale*scale);
    const U step=Scale/scale;
    for(U y=0;y<h*scale;++y){
        auto* row=result->data()+y*w*scale;
        const auto* in=bytes.data()+(h*scale-1-y)*step*w*Scale*4;
        if(step==1){std::memcpy(row,in,w*Scale*4);continue;}
        // Bound the 256x512 prompt sheet and larger atlases to 2x.
        for(U x=0;x<w*scale;x++){
            auto* a=in+x*8;
            auto* b=a+w*Scale*4;
            auto* out=reinterpret_cast<unsigned char*>(row+x);
            for(U c=0;c<4;c++)out[c]=(a[c]+a[c+4]+b[c]+b[c+4]+2)/4;
        }
    }
    ++replacements;
#ifdef _WIN32
    // The HD atlas redraws glyphs alone. Carry over the keyboard cursor
    // patch reserved at the bottom of the file-select sheet.
    if(prompt && w==256 && h==512)
        for(U y=scale;y<5*scale;++y)for(U x=scale;x<5*scale;++x)
            (*result)[y*w*scale+x]=0xffffffffu;
#endif
    return result;
}
bool texture(const Assets& assets,Frame& frame,const Memory& ram,U src,U w,U h,U format,Draw::Constants& params,
             const unsigned char* original=nullptr,const char* preparedKey=nullptr,UiImages* cache=nullptr) {
    const auto bytes=textureBytes(w,h,format);
    const auto* pixels=original?original:ram.at(src,bytes);
    if(!pixels || !bytes)return false;
    params.width=w;params.height=h;
    // A glyph or staging allocation may be rewritten between two draws
    // of the same view. A recorded draw retains its old image. Only the
    // address lookup is retired when those bytes change.
    char key[64];
    const Wide content=preparedKey || cache?0:textureKey(key,pixels,w,h,format);
    for(auto it=frame.images.begin();it!=frame.images.end();++it){
        if(it->source!=src || it->width!=w || it->height!=h || it->format!=format)continue;
        if(cache?cache->current(frame,*it,pixels,bytes):
                 it->compiledKey==preparedKey && it->content==content){
            params.texel=it->offset;
            return true;
        }
        frame.images.erase(it);
        break;
    }
    if(cache && cache->restore(frame,src,pixels,bytes,format,params)){
#ifdef SARIA_VERIFY_VIEWS
        if(!cache->fontMode){
        // Independently resolve the original bytes without a cross-frame cache.
        Frame check;
        Draw::Constants expected{};
        if(!texture(assets,check,ram,src,w,h,format,expected))return false;
        if(expected.texel&preparedTexture){
            if(expected.texel!=params.texel)return false;
        }else if(!(params.texel&atlasTexture) ||
                 check.pixels!=*frame.atlases[params.texel&~atlasTexture])return false;
        }
#endif
        frame.images.push_back({src,w,h,params.texel,format,preparedKey,content});
        return true;
    }
    bool limited=false;
    if(cache){
        const auto hash=textureKey(key,pixels,w,h,format);
        if(cache->fontMode && w<=512 && h<=512){
            const U scale=w*h>32768 || w>256 || h>256?2:4;
            limited=!frame.canScaleText(size_t(w)*h*scale*scale);
            if(auto hd=limited ? nullptr : fontImage(pixels,w,h,format,hash,scale)){
                if(frame.attach(hd,w*scale,h*scale,params.texel)){
                    frame.images.push_back({src,w,h,params.texel,format,preparedKey,content});
                    cache->remember(frame,src,pixels,bytes,format,params);
                    return true;
                }
            }
        }
    }
    Wide size{};
    const auto* rgba=saria_asset(&assets,preparedKey?preparedKey:key,&size);
    // A missing predecoded entry may still have a validated original CMB plane.
    if(preparedKey && (!rgba || size!=4*w*h))return false;
    if(rgba){
        if(size!=4*w*h)return false;
        params.texel=preparedTexture|U((rgba-assets.data)/4);
    }else if(cache){
        auto image=std::make_shared<Atlas>(w*h);
        expandPixels(pixels,w,h,format,reinterpret_cast<unsigned char*>(image->data()));
        if(!frame.attach(std::move(image),params))return false;
    }else{
        if(frame.pixels.size()+frame.atlasWords+w*h>4194304)return false;
        params.texel=U(frame.pixels.size());
        frame.pixels.resize(frame.pixels.size()+w*h);
        expandPixels(pixels,w,h,format,reinterpret_cast<unsigned char*>(frame.pixels.data()+params.texel));
    }
    frame.images.push_back({src,w,h,params.texel,format,preparedKey,content});
    // Do not replace an HD cache entry with a temporary native fallback.
    if(cache && !limited)cache->remember(frame,src,pixels,bytes,format,params);
    return true;
}
U packColor(const unsigned char* values,U count);
U uiSampler(const Memory& ram,U material){
    return samplerWrap(ram.get(material+0x144),ram.get(material+0x148)) |
           (ram.get(material+0x13c)==1?linearFilter:0u);
}
bool uiTexture(UiImages& cache,const Assets& assets,Frame& frame,const Memory& ram,U material,Draw::Constants& params){
    if(!ram.at(material,0x168))return false;
    U src=ram.get(material+0x158),dims=ram.get(material+0x15c),format=ram.get(material+0x164);
    constexpr U formats[]={0x14016752,0x14016754,0x80346752,0x83636754,0x80336752,0x14016758,
        0,0x14016756,0x14016757,0x67606758,0x67616756,0x67616757,0x675a,0x675b};
    const auto mode=OOT3D::HDFont::CurrentMode();
    if(cache.fontMode!=mode){cache.clear();cache.fontMode=mode;}
    if(format>=std::size(formats) || !texture(assets,frame,ram,src,dims&65535,dims>>16,
                                             formats[format],params,nullptr,nullptr,&cache))return false;
    if(params.texel&atlasTexture){
        const size_t size=frame.atlases[params.texel&~atlasTexture]->size();
        if(size>params.width*params.height){
            U scale=size==4*params.width*params.height?2:4;
            params.width*=scale;params.height*=scale;
        }
    }
    return true;
}
}
namespace {
struct UiLayout {
    U obj{},base{},index{},start{},count{},topology{};
    U offsets[6]{},strides[6]{},capacity{},bytes{};
};
// 0x3fb5ec builds a hardware attribute table, binds uniforms and submits
// one indexed UI instance. Vulkan can consume the planar buffers directly.
bool readUi(Platform& app,U stack,U node,UiLayout& layout){
    auto& ram=app.ram;
    if(!ram.at(node,0x358))return false;
    const U material=ram.get(node+0x350),instance=ram.get(node+0x354);
    if(!ram.at(material,0x1b8) || !ram.at(instance,0x1dc))return false;
    const U desc=ram.get(material);
    if(!ram.at(desc,40))return false;
    const U flags=ram.get(desc+0x1c);
    layout.obj=node+0x18;
    layout.count=ram.get(instance+0x174);
    layout.topology=(flags&0x20)?4:5;
    // Static nodes bind once. Dynamic nodes select the current buffer
    // pair on every draw. Preserve the node's visible binding state.
    auto* ready=ram.at(node+6,1);
    if(!*ready || (flags&0x100)){
        const U pair=ram.get(material+0x124);
        if(pair>=2)return false;
        ram.put(node+0x50,ram.get(material+0x1a0+4*pair));
        ram.put(node+0x54,ram.get(material+0x1a8+4*pair));
        *ready=1;
    }
    layout.base=ram.get(node+0x50);
    layout.index=ram.get(node+0x54);
    const U capacity=ram.get(desc+12)?ram.get(desc+12):4;
    if(capacity>65536)return false;
    U offset=0;
    auto plane=[&](U slot,U width,U skip){
        if(flags&skip)return;
        layout.offsets[slot]=offset;
        layout.strides[slot]=width;
        offset+=capacity*width;
    };
    // Position, normal, first UV, color, second UV (0x40fca0..0x40fdf4).
    plane(0,12,0);
    plane(1,12,0x80);
    plane(3,8,0x10);
    plane(2,16,8);
    plane(4,8,0x40);
    // Saria UI meshes can have a separately allocated index buffer below
    // the planar vertex block. The descriptor, not their gap, sets its size.
    layout.capacity=capacity;
    layout.bytes=offset;
    auto& rows=app.uniforms;
    std::memcpy(rows+8,ram.at(instance+0xf0,32),32);
    for(U slot=0;slot<2;++slot)if(ram.get(material+0x158+slot*48)){
        std::memcpy(rows+10+slot*4,ram.at(instance+0x110+slot*48,48),48);
    }
    // The game supplies a 3x4 camera and a local affine transform.
    float view[3][4],model[3][4];
    std::memcpy(view,ram.at(0x5b5018,48),48);
    if(!app.prepareUiModel(stack,node,instance,view[0],rows[8]))return false;
    std::memcpy(model,ram.at(instance+12,48),48);
    for(U i=0;i<3;++i)for(U j=0;j<4;++j){
        float value=j==3?view[i][3]:0.f;
        for(U k=0;k<3;++k)value+=view[i][k]*model[k][j];
        rows[20+i][j]=value;
    }
    return true;
}
// The comparison build observes DrawElements after the original setup.
bool boundUi(const Memory& ram,const Context& c,UiLayout& layout){
    const U obj=c.r[0];
    if(!ram.at(obj,0x340) || !ram.at(c.r[13],4) || c.r[3]!=0x1403 ||
       !((c.r[14]==0x3fb998 && c.r[1]==5) || (c.r[14]==0x3fb984 && c.r[1]==4)))return false;
    layout={obj,ram.get(obj+56),ram.get(obj+60),ram.get(c.r[13]),c.r[2],c.r[1]};
    if(layout.index<=layout.base)return false;
    layout.capacity=65536;
    layout.bytes=layout.index-layout.base;
    const U slots=ram.get(obj+0x44);
    if(!slots || slots>6)return false;
    auto& offsets=layout.offsets;
    auto& strides=layout.strides;
    constexpr U widths[]={12,12,16,8,8,8};
    constexpr U formats[]={11,11,15,7,7,7};
    for(U k=0;k<slots;++k){
        U field=obj+0x4c+k*16;
        U slot=ram.get(field);
        if(slot>=6 || strides[slot] || ram.get(field+8)!=widths[slot] ||
           ram.get(field+12)!=formats[slot])return false;
        offsets[slot]=ram.get(field+4);
        strides[slot]=widths[slot];
    }
    return true;
}
}
// Copy the referenced vertices now, before the game recycles dynamic buffers.
bool Platform::draw(Context& c){
    if(c.svc==DrawIndexed && c.r[14]==0x45279c)return drawScene(c);
    reason="unsupported indexed draw";
    UiLayout layout;
    if(c.svc==DrawUi){
        // Enter at the node's draw method, before command-list allocation.
        const U node=c.r[0];
        if(!ram.at(node,0x35c))return false;
        const U instance=ram.get(node+0x354);
        if(!ram.at(instance,0x178))return false;
        if(std::bit_cast<int32_t>(ram.get(instance+0x174))<3)return true;
        const U state=ram.get(node+0x358);
        if(!setLights(state) || !readUi(*this,c.r[13],node,layout))return false;
        const U desc=ram.get(ram.get(node+0x350));
        *ram.at(state+10,1)=ram.get(desc+0x1c)&1;
        if(!selectFog(state))return false;
    }else if(!boundUi(ram,c,layout))return false;
    const auto& [obj,base,index,start,n,topology,offsets,strides,capacity,vertexBytes]=layout;
    if(!strides[0] || !base || !index || !ram.at(base,vertexBytes) || n<3 || n>65535 ||
       (topology==4 && n%3) || frame.vertices.size()+frame.sharedVertices+n>1048576 ||
       Wide(index)+start>UINT32_MAX || !ram.at(index+start,2*n))return false;
    Draw d{};
    d.first=U(frame.vertices.size());d.count=n;
    if(topology==4)d.params.flags=2;
    U material=ram.get(obj+0x338);
    UiProgram program{};
    U alpha=7;
    if(ram.at(material,0x168)){
        // The first word selects the live descriptor. Instances may use
        // an inline copy at +4 or an external descriptor.
        const U desc=ram.get(material);
        const U blend=ram.get((desc?desc:material+4)+0x20)&65535;
        if(blend==2)d.params.flags|=4;
        if(blend<=3)d.uiState=blend|(2u<<2);
        if(ram.at(desc,40)){
            const U options=ram.get(desc+0x1c),depth=ram.get(desc+0x20)>>16;
            if(blend>3 || depth>3)return false;
            d.uiState=blend|(depth<<2)|((options&4)?0u:16u);
            if((options&2) && ram.at(material,0x1b8)){
                U func=ram.get(material+0x1b0)&65535;
                if(func>=0x200 && func<=0x207){
                    float value;
                    std::memcpy(&value,ram.at(material+0x1b4,4),4);
                    if(!std::isfinite(value))return false;
                    alpha=func-0x200;
                    d.sampling|=U(std::clamp(value,0.f,1.f)*255.f+.5f);
                }
            }
            U count=ram.get(desc+36);
            if(count && count<=6){
                program=uiProgram(ram.at(desc+40,count*40),count);
                if(!program.program)renderEvent(RenderJournal::Material,"UI program",c.fault_pc,material,count);
            }
        }
        // US Rev 1's sampler constructor (0x348a90) maps GL wrap modes to
        // separate S/T enums via 0x308390. The field at +0x120 is unrelated.
        d.sampling|=uiSampler(ram,material);
    }
#ifdef SARIA_VERIFY_VIEWS
    d.marker=ram.get(ram.get(obj)+8);
#else
    d.marker=obj;
#endif
    std::memcpy(d.params.projection,uniforms,sizeof(d.params.projection));
    std::memcpy(d.params.model,uniforms+20,sizeof(d.params.model));
    if(ram.get(material+0x158) && !uiTexture(uiImages,assets,frame,ram,material,d.params)){
        reason="unsupported UI texture";
#ifndef __ANDROID__
        auto m=ram.get(obj+0x338);
        std::fprintf(stderr,"texture %x dimensions %x format %x\n",ram.get(m+0x158),ram.get(m+0x15c),ram.get(m+0x164));
#endif
        return false;
    }
    {
        UiData ui{};
        std::memcpy(ui.view,uniforms+4,sizeof(ui.view));
        ui.fog=captureFog();
        if(strides[1]){
            // Normal-bearing UI uses the scene lighting branch with three
            // directional sources. Keep the light state at submission.
            ui.lights=U(frame.pixels.size())+1;
            frame.pixels.resize(frame.pixels.size()+lightWords);
            auto* lights=frame.pixels.data()+ui.lights-1;
            std::memcpy(lights,uniforms+8,32);
            std::memcpy(lights+8,uniforms+80,144);
        }
        ui.program=program.program;
        // 0x3fba54 selects colors from the animated instance on each draw.
        const U instance=ram.get(obj+0x33c);
        // 0x3fbc1c reads a signed offset in depth-buffer units. Both
        // the game's 0x6030 depth attachment and our UI pass use D16.
        d.uiDepthBias=std::bit_cast<float>(ram.get(instance+0x1e0));
        if(!std::isfinite(d.uiDepthBias))return false;
        if(const auto* colors=ram.at(instance,0x1dc)){
            for(U k=0;k<6;++k)ui.colors[k]=packColor(colors+0x17c+16*k,4);
        }
        if(program.second && ram.get(material+0x188)){
            Draw::Constants second{};
            if(!uiTexture(uiImages,assets,frame,ram,material+0x30,second)){
                reason="unsupported secondary UI texture";
                return false;
            }
            ui.image=second.texel;ui.width=second.width;ui.height=second.height;
            ui.sampling=uiSampler(ram,material+0x30);
        }
        ui.sampling|=alpha<<16;
        constexpr U words=sizeof(ui)/4;
        if(frame.pixels.size()+frame.atlasWords+words>4194304)return false;
        U at=U(frame.pixels.size());
        frame.pixels.resize(at+words);
        std::memcpy(frame.pixels.data()+at,&ui,sizeof(ui));
        d.params.flags|=(at+1)<<3;
    }
    // SariaUI+ queues the very same model for both screens. Match the live
    // upload, including animated UVs, before filtering the two draws.
    const U quads=n/6;
    bool hud=false;
    if(topology==4 && n%6==0 && (quads==92 || quads<=4) && strides[0]==12 &&
       strides[3]==8 && strides[2]==16 && offsets[3]==48*quads &&
       offsets[2]==80*quads && vertexBytes>=144*quads){
        namespace H=OOT3D::HUD;
        auto hash=H::HashStart;
        for(U j=0;j<80*quads;j+=4){
            auto value=ram.get(base+j);
            if(quads==92 && j>=48*quads){
                const U uv=j-48*quads;
                value=OOT3D::AtlasSeams::MagicWord(uv/32,(uv%32)/4,value);
            }
            hash=H::HashWord(hash,value);
        }
        auto geometry=hash;
        for(U j=80*quads;j<144*quads;j+=4)hash=H::HashWord(hash,ram.get(base+j));
        hud=H::IsRouted(hash,quads) || H::IsRoutedGeometry(geometry,quads);
    }
    // The screen is only known at FinishView. Label contiguous triangle
    // ranges now so the pass can discard the other screen without copying.
    if(hud)d.count=0;
    for(U i=0;i<n;++i){
        uint16_t id;
        std::memcpy(&id,ram.at(index+start+2*i,2),2);
        if(id>=capacity){
            // Particle strips connect quads with duplicate indices. The US
            // sword sparks end in 63,63,64 for 64 vertices. This last
            // connector cannot cover a pixel and has no next quad.
            if(topology==5 && n>=4 && i==n-1 && id==capacity){
                U pair=ram.get(index+start+2*(i-2));
                if((pair&65535)==(pair>>16)){
                    --d.count;
                    break;
                }
            }
            // The same one-past sentinel can occupy an internal connector
            // on a dynamic additive strip. Reconstruct only the duplicate
            // between two complete, consecutive quads. Never dereference it.
            if(c.svc!=DrawUi || topology!=5 || (d.uiState&3)!=2 ||
               !(ram.get(ram.get(material)+0x1c)&0x100) || id!=capacity ||
               i%6!=5 || i+6>=n)return false;
            const auto at=index+start+2*i;
            const U pair=ram.get(at-4),next=ram.get(at+2);
            const U first=next&65535;
            if((pair>>16)!=(pair&65535) || (pair&65535)+1!=first ||
               first+3>=capacity || (next>>16)!=first+2 ||
               ram.get(at+6)!=((first+1)|((first+3)<<16)))return false;
            id=uint16_t(first);
            ++repairedConnectors;
        }
        if(hud && i%3==0){
            const U route=OOT3D::HUD::KeepTriangle(quads,id,true)?3:4;
            if(d.count && route!=d.screen){
                frame.draws.push_back(d);
                d.first+=d.count;
                d.count=0;
            }
            d.count+=3;
            d.screen=route;
        }
        auto stream=[&](U slot){return ram.at(base+offsets[slot]+id*strides[slot],strides[slot]);};
        for(U k=0;k<6;++k)if(Wide(offsets[k])+(id+1)*strides[k]>vertexBytes)return false;
        Vertex v{};
        std::memcpy(v.position,stream(0),12);
        if(strides[1]){
            float normal[3];
            std::memcpy(normal,stream(1),12);
            if(!v.setNormal(normal))return false;
        }
        // A shared glyph mesh can be drawn first with black ink, then with
        // white. The per-instance color also carries the routed HUD fade.
        // Lit draws already apply f8 in the vertex shader.
        if(strides[2]){
            std::memcpy(v.color,stream(2),16);
            if(!strides[1])for(U k=0;k<4;++k)v.color[k]*=uniforms[8][k];
        }else if(strides[1])std::fill_n(v.color,4,1.f);
        else std::memcpy(v.color,uniforms[8],16);
        // 0x3fbab4 and 0x314538 set f89.xyz to zero. Both active
        // samplers select UV0, each with its own matrix. With only the
        // second texture enabled, the shader retains the view position.
        auto affine=[&](U row,const float* point){
            const auto* m=uniforms[row];
            return m[0]*point[0]+m[1]*point[1]+m[2]*point[2]+m[3];
        };
        float source[3]{};
        if(d.params.width){
            if(strides[3])std::memcpy(source,stream(3),8);
        }else if(program.second){
            float position[3];
            for(U k=0;k<3;++k)position[k]=affine(20+k,v.position);
            for(U k=0;k<3;++k)source[k]=affine(4+k,position);
        }
        for(U k=0;k<2;++k){
            if(d.params.width)v.uv[k]=affine(10+k,source);
            if(program.second)v.uv1[k]=affine(14+k,source);
        }
        frame.vertices.push_back(v);
    }
    frame.draws.push_back(d);
    return true;
}
// The game finishes the main camera, optional second eye and lower
// display separately. Store the destination on each draw when that pass
// closes. There is no dependency on a graphics command address.
bool Platform::finishView(U target){
    reason="unexpected display pass";
    U screen=0;
    switch(target){
    case 0x400:break;
    case 0x410:screen=2;break;
    case 0x401:screen=1;break;
    default:return false;
    }
    const U bit=1u<<screen;
    if((views&bit) || routed>frame.draws.size())return false;
    views|=bit;
    auto begin=frame.draws.begin()+routed;
    frame.draws.erase(std::remove_if(begin,frame.draws.end(),[&](const Draw& draw){
        return (draw.screen==3 && screen==1) || (draw.screen==4 && screen!=1);
    }),frame.draws.end());
    while(routed<frame.draws.size())frame.draws[routed++].screen=screen;
    return true;
}
bool Platform::copyBuffer(U destination,U source,U bytes){
    reason="invalid graphics buffer copy";
    if(!ram.at(destination,bytes) || !ram.at(source,bytes) || copies.size()>=65536)return false;
    // The game can still write to staging memory before submission.
    // Keep order, including when a later copy uses an earlier destination.
    copies.push_back({destination,source,bytes});
    return true;
}
bool Platform::drainCopies(size_t end){
    for(;copied<end;++copied){
        const auto& copy=copies[copied];
        // Arena extents can change after a copy is queued. Resolve both
        // spans again at the point where the staging bytes are consumed.
        if(!copy.bytes)continue;
        auto* dest=ram.at(copy.destination,copy.bytes);
        const auto* src=ram.at(copy.source,copy.bytes);
        if(!dest || !src){
            reason="retired graphics transfer range";
            return false;
        }
        std::memmove(dest,src,copy.bytes);
    }
    return true;
}
void Platform::recycleFrame(){
    // Presentation has copied the live data. Never drop a partially
    // recorded draw or a staging reference to satisfy memory pressure.
    if(trimFramePending){
        frame=Frame{};
        decltype(copies){}.swap(copies);
        trimFramePending=false;
    }else frame.clear();
}
void Platform::trimMemory(){
    // The game thread owns these lookups. Frames already submitted keep
    // their own pixels, meshes and palettes. Never force early uploads.
    uiImages.clear();
    geometryStore.trim();
    requestCueTrim();
    romCache.clear();
    trimFramePending=true;
    if(copies.empty() && frame.vertices.empty() && frame.indices.empty() &&
       frame.pixels.empty() && frame.images.empty() && frame.draws.empty() &&
       frame.atlases.empty() && frame.meshes.empty() && !frame.shadowStep[3])recycleFrame();
    trimPending=copied!=copies.size();
    if(!trimPending){
        heaps.trim(ram);
        for(const auto& pool:assetPools)pool.trim(ram);
    }
}
bool Platform::retireStorage(U address,U bytes,bool shrinking){
    if(!bytes)return true;
    if(!ram.at(address,bytes))return false;
    const U end=address+bytes;
    auto touches=[&](U at,U size){return at<end && Wide(at)+size>address;};
    // A later upload may consume an earlier destination. Complete the
    // ordered prefix through the last use of this allocation before its
    // allocator can overwrite it. Unrelated later writes stay deferred.
    for(size_t i=copies.size();i>copied;--i){
        const auto& transfer=copies[i-1];
        if(touches(transfer.source,transfer.bytes) || touches(transfer.destination,transfer.bytes)){
            if(!drainCopies(i))return false;
            break;
        }
    }
    for(auto& pool:assetPools){
        const U guard=pool.discard(ram,address,end,shrinking);
        U ignored{};
        if(guard && !defaultStorage(main.tls,false,guard,ignored))return false;
    }
    romCache.discard(ram,address,end);
    if(!ram.retirePages(address,bytes))return false;
    heaps.discard(ram,address,end,shrinking);
    forgetArchives(address,bytes);
    std::erase_if(models,[&](const auto& mesh){return touches(mesh.first,24);});
    // Already captured images and submitted geometry retain shared ownership.
    // Only drop address-based lookups. Reuse may happen within this frame.
    uiImages.discard(address,end);
    auto invalidate=[&](Frame& f){
        std::erase_if(f.images,[&](const auto& image){
            return touches(image.source,textureBytes(image.width,image.height,image.format));
        });
    };
    invalidate(frame);
    invalidate(building);
    for(auto& effect:effects)
        if(touches(effect.settings,4))effect.settings=0;
    if(touches(sceneMesh,12))sceneMesh=0;
    if(touches(sceneMaterial,12))sceneMaterial=0;
    if(touches(animatedMaterial,12))animatedMaterial=colorMask=0;
    return true;
}
bool Platform::presentFrame(){
    collectIdleCues();
    reason="unfinished display pass";
    if(routed!=frame.draws.size() || !drainCopies(copies.size()))return false;
    copies.clear();
    copied=0;
    // An earlier pressure request may have arrived during an upload.
    // Reclaim the free pages now that all staging references are gone.
    if(trimPending)trimMemory();
    if(routed && display!=Display::Released && display!=Display::Closed){
        reason="native display unavailable";
        // Display the pause layout even when menu touch is disabled.
        frame.menuId=menuPage();
        if(!frame.menuId && currentMenu(true)==OOT3D::AndroidPointer::Menu::Pause)
            frame.menuId=menuPage(true);
        frame.menu=(frame.menuId&255)!=U(OOT3D::AndroidPointer::Menu::None);
        if((frame.menuId&255)==U(OOT3D::AndroidPointer::Menu::Pause))snapshotPauseLayers();
        struct TitleMemory {
            Memory& ram;
            std::optional<U> Read(U at){return ram.at(at,4)?std::optional<U>{ram.get(at)}:std::nullopt;}
        } title{ram};
        frame.title=!frame.menu && OOT3D::TitleScreen::CopyrightAlpha(title,ram.get(0x50bb50)).has_value();
        if(!present || !present(*this,frame))return false;
        ++submitted;
        drawCount+=U(routed);
    }
    routed=views=fogOffset=0;
    recycleFrame();
    return true;
}

#ifdef SARIA_VERIFY_VIEWS
bool Platform::compareViews(U items,U first,U count)const{
    size_t copyIndex=0;
    if(first>count || !ram.at(items,Wide(count)*28))return false;
    U current=0,pending=0,top=0;
    for(U i=first;i<count;++i){
        const U cmd=items+28*i;
        const U kind=ram.get(cmd)&255,addr=ram.get(cmd+4),length=ram.get(cmd+8);
        if(kind==0){
            U bytes=ram.get(cmd+12);
            if(copyIndex>=copies.size())return false;
            const auto& copy=copies[copyIndex++];
            if(copy.source!=addr || copy.destination!=length || copy.bytes!=bytes)return false;
            continue;
        }
        if(kind==1){
            if(!ram.at(addr,length))return false;
            while(current<frame.draws.size()){
                auto marker=frame.draws[current].marker;
                if(marker<addr || marker-addr>length)break;
                ++current;
            }
        }else if(kind==3){
            U dims=ram.get(cmd+16);
            if(dims!=0x19000f0 && dims!=0x19001e0 && dims!=0x14000f0)return false;
            U view=dims==0x14000f0?1:(top++?2:0);
            while(pending<current)if(frame.draws[pending++].screen!=view)return false;
        }else return false;
    }
    return pending==frame.draws.size() && copyIndex==copies.size();
}
#endif
}

namespace saria::port {
namespace {
U bufferAddress(U offset){
    if(offset<0x600000)return 0x1f000000+offset;
    if(offset>=0x08000000 && offset<0x10000000)return 0x0c000000+offset;
    return 0;
}
}
Platform::Model Platform::modelRecord(U at,U bytes) const {
    for(auto it=archives.upper_bound(at);it!=archives.begin();){
        --it;
        const U offset=at-it->first;
        if(offset>=64*1024*1024)break;
        const auto& file=it->second;
        ModelIndex::Entry entry;
        if(offset>=file.bytes || !file.models.find(file.first+offset,entry) ||
           entry.offset<file.first || Wide(entry.offset-file.first)+entry.size>file.bytes)continue;
        const auto* header=file.source+entry.offset;
        const U address=it->first+(entry.offset-file.first);
        // A later allocation can reuse the same address. The complete
        // record and its live model header must still match this slice.
        const auto* live=ram.at(address,entry.size);
        if(!live || std::memcmp(header,live,68) || Wide(at-address)+bytes>entry.size)continue;
        return {address,header,&file.models,entry};
    }
    return {};
}
Platform::Model Platform::modelAt(U shape) const {
    const auto model=modelRecord(shape,0x108);
    if(!model.source || shape-model.address<ModelIndex::word(model.source+48) ||
       Wide(shape-model.address)+0x108>ModelIndex::word(model.source+56))return {};
    return model;
}
const unsigned char* Platform::originalModel(U address,U length) const {
    if(length<68 || !ram.at(address,length))return nullptr;
    // Smaller allocations can reuse part of an earlier upload. Check the
    // complete model header before accepting any underlying file slice.
    for(auto it=archives.upper_bound(address);it!=archives.begin();){
        --it;
        const U offset=address-it->first;
        if(offset>=64*1024*1024)break;
        const auto& file=it->second;
        if(Wide(offset)+length<=file.bytes &&
           !std::memcmp(file.source+file.first+offset,ram.at(address,68),68))
            return file.source+file.first+offset;
    }
    return nullptr;
}
namespace {
struct Affine {
    float m[3][4];
    bool load(const Memory& ram,U address){
        const auto* data=ram.at(address,sizeof(m));
        if(!data)return false;
        std::memcpy(m,data,sizeof(m));
        return true;
    }
    void translate(const float* offset){
        for(auto& row:m)for(U j=0;j<3;++j)row[3]+=row[j]*offset[j];
    }
    Affine operator*(const Affine& rhs) const {
        Affine result{};
        for(U i=0;i<3;++i)for(U j=0;j<4;++j){
            float value=j==3?m[i][3]:0.f;
            for(U k=0;k<3;++k)value+=m[i][k]*rhs.m[k][j];
            result.m[i][j]=value;
        }
        return result;
    }
};
static_assert(sizeof(Affine)==48);
struct JointPalette {
    Affine transforms[20];
    U count{};
    // Shared by the initial geometry bind and later pose animation.
    // Smooth groups with several joints use a separate inverse bind
    // matrix. A single joint always follows the rigid path.
    bool build(Memory& ram,U renderer,U shape,U group){
        if(!ram.at(group,20) || ram.get(group)!=0x736d7270)return false;
        const U mode=ram.get(group+12)&65535;
        count=ram.get(group+12)>>16;
        if(!count || count>std::size(transforms))return false;
        const U list=group+int16_t(ram.get(group+16));
        const U skeleton=ram.get(renderer+8);
        if(!ram.at(list,2*count) || !ram.at(skeleton,24))return false;
        const U matrices=ram.get(skeleton+20),inverse=ram.get(skeleton+8);
        float offset[3];
        std::memcpy(offset,ram.at(shape+24,sizeof(offset)),sizeof(offset));
        Affine camera;
        if(!camera.load(ram,0x5b5018))return false;
        for(U j=0;j<count;++j){
            uint16_t joint;
            std::memcpy(&joint,ram.at(list+2*j,2),2);
            Affine local;
            if(joint>32767 || !local.load(ram,matrices+48*joint))return false;
            if(mode==2 && count>1){
                Affine bind;
                if(!bind.load(ram,inverse+48*joint))return false;
                bind.translate(offset);
                local=local*bind;
            }else local.translate(offset);
            transforms[j]=camera*local;
        }
        auto* scratch=ram.at(renderer+0x90,count*48);
        if(!scratch)return false;
        std::memcpy(scratch,transforms,count*48);
        return true;
    }
};
bool applyPose(Frame& mesh,U marker,U count,const void* transforms){
    for(auto& draw:mesh.draws)if(draw.marker==marker){
        if(draw.bones){
            if(draw.bones!=count || Wide(draw.palette)+12*count>mesh.pixels.size())return false;
            std::memcpy(mesh.pixels.data()+draw.palette,transforms,48*count);
        }else std::memcpy(draw.params.model,transforms,48);
    }
    return true;
}
}
// 0x452914 updates only visible shapes. Preserve the title's selected
// handle for the material animation that immediately follows.
bool Platform::poseScene(U renderer){
    reason="native skeletal pose";
    if(!ram.at(renderer,0x90))return false;
    if(!*ram.at(renderer+0x14,1))return true;
    const U table=ram.get(ram.get(ram.get(renderer+4)+4)+12);
    if(!ram.at(table,20))return false;
    const U count=ram.get(ram.get(table)+8),meshes=ram.get(table+16);
    const U visibility=ram.get(renderer+0x6c),handles=ram.get(renderer+0x5c);
    if(count>16384 || (count && !ram.at(meshes,12*count)))return false;
    for(U i=0;i<count;++i){
        const U mesh=meshes+i*12,entry=ram.get(mesh),directory=ram.get(mesh+4);
        if(!ram.at(entry,4) || !ram.at(directory,8))return false;
        auto* visible=ram.at(visibility+(ram.get(entry)>>24),1);
        if(!visible)return false;
        if(!*visible)continue;
        const U shapeId=ram.get(entry)&65535;
        const U shape=ram.get(directory)+(ram.get(ram.get(directory+4)+shapeId*2)&65535);
        if(!ram.at(shape,264) || ram.get(shape)!=0x64706573)return false;
        const U groups=ram.get(shape+8)&65535,handle=handles+i*24;
        ram.put(renderer+0x60,handle);
        auto it=models.find(handle);
        if(!groups)continue;
        if(it==models.end() || !ram.at(shape+264,groups*2))return false;
        for(U j=0;j<groups;++j){
            const U group=shape+(ram.get(shape+264+2*j)&65535);
            JointPalette palette;
            if(!palette.build(ram,renderer,shape,group) ||
               !applyPose(it->second,j,palette.count,palette.transforms))return false;
        }
    }
    return true;
}
// 0x3143a8 uses the game's 256-entry sine/cosine table. Each row
// supplies both the value and the slope for a fractional table index.
bool Platform::uvTransform(U source,void* rows)const{
    const auto* data=ram.at(source,24);
    if(!data)return false;
    float uv[5];
    std::memcpy(uv,data+4,20);
    const float angle=uv[4]*std::bit_cast<float>(ram.get(0x314478));
    if(!std::isfinite(angle))return false;
    const float position=std::fmod(std::abs(angle),256.f);
    const U step=U(position);
    const float t=position-float(step);
    float values[4];
    std::memcpy(values,ram.at(0x4df42c+16*step,16),16);
    const float sine=(angle<0?-1.f:1.f)*(values[0]+values[2]*t);
    const float cosine=values[1]+values[3]*t;
    const float matrix[12]={
        uv[0]*cosine,-uv[0]*sine,0,uv[0]*(.5f*sine-.5f*cosine+.5f-uv[2]),
        uv[1]*sine,uv[1]*cosine,0,uv[1]*(-.5f*sine-.5f*cosine+.5f-uv[3]),
        0,0,1,0
    };
    std::memcpy(rows,matrix,sizeof(matrix));
    return true;
}
// The game's mesh table carries an independent shape and material
// selector. Resolve both before any attribute or primitive is read.
bool Platform::buildShape(U renderer,U mesh){
    reason="native scene binding";
    if(!ram.at(renderer,0x90) || !ram.at(mesh,12))return false;
    const U record=ram.get(mesh),directory=ram.get(mesh+4),table=ram.get(mesh+8);
    if(!ram.at(record,4) || !ram.at(directory,36) || !ram.at(table,16))return false;
    const U shapeId=ram.get(record)&65535,materialId=(ram.get(record)>>16)&255;
    const U shape=ram.get(directory)+(ram.get(ram.get(directory+4)+shapeId*2)&65535);
    if(!ram.at(shape,264) || ram.get(shape)!=0x64706573)return false;
    sceneMesh=mesh;
    sceneMaterial=ram.get(table+12)+materialId*0x1cc;
    if(!ram.at(sceneMaterial,12))return false;
    const U material=ram.get(sceneMaterial),state=ram.get(renderer+16);
    if(!ram.at(material,348))return false;
    const auto* colors=ram.at(material+0xa4,8);
    for(U k=0;k<4;++k){
        uniforms[8][k]=colors[k+4]*(1.f/255.f);
        uniforms[9][k]=colors[k]*(1.f/255.f);
    }
    const auto* projected=ram.at(state+0x1b5,1);
    const U coords=ram.get(material+12);
    if(coords>3)return false;
    for(U i=0;i<3;++i){
        constexpr U locations[]={10,14,17};
        auto* rows=uniforms+locations[i];
        if(i>=coords){
            std::memset(rows,0,48);
            for(U j=0;j<3;++j)rows[j][j]=1;
        }else if(!i && projected && *projected){
            const auto* matrix=ram.at(ram.get(state+0x1a8)+48,48);
            if(!matrix)return false;
            std::memcpy(rows,matrix,48);
        }else if(!uvTransform(material+0x58+i*24,rows))return false;
    }
    const U object=ram.get(renderer+4);
    SceneBinding binding{shape,ram.get(object+0x2c),ram.get(object+0x30)};
    std::memcpy(binding.offsets+1,ram.at(directory+8,28),28);
    reason="native scene primitive";
    const U groups=ram.get(shape+8)&65535;
    if(!ram.at(shape+264,groups*2))return false;
    for(U j=0;j<groups;++j){
        const U group=shape+(ram.get(shape+264+2*j)&65535);
        JointPalette palette;
        if(!palette.build(ram,renderer,shape,group))return false;
        std::memcpy(uniforms+20,palette.transforms,48*palette.count);
        const U lists=ram.get(group+8);
        if(lists>65535 || !ram.at(group+20,lists*2))return false;
        for(U k=0;k<lists;++k){
            const U list=group+(ram.get(group+20+2*k)&65535);
            if(!ram.at(list,16) || ram.get(list)!=0x206d7270)return false;
            const U records=ram.get(list+8);
            if(records>65535 || !ram.at(list+16,records*8))return false;
            for(U n=0;n<records;++n){
                const U at=list+16+8*n,indices=ram.get(at+4);
                if((ram.get(at)&65535)!=0x1403 ||
                   !scenePrimitive(binding,group,j,indices>>16<<1,indices&65535,2))return false;
            }
        }
    }
    return true;
}
bool Platform::drawScene(Context& c){
    reason="unrecognized scene mesh";
    const U obj=c.r[0],count=c.r[2],sp=c.r[13];
    const U indexBytes=c.r[3]==0x1401?1:2;
    if(!ram.at(sp,84) || c.r[1]!=4 || (indexBytes==2 && c.r[3]!=0x1403))return false;
    if(!ram.at(obj,40))return false;
    SceneBinding binding{ram.get(sp+12),bufferAddress(ram.get(obj+32)),bufferAddress(ram.get(obj+36))};
    std::memcpy(binding.offsets,ram.at(sp+52,32),32);
    return scenePrimitive(binding,c.r[9],ram.get(sp+8),ram.get(sp),count,indexBytes);
}
bool Platform::scenePrimitive(const SceneBinding& inputs,U group,U marker,U start,U count,U indexBytes){
    if(!count || count>65535 || count%3 ||
       building.indices.size()+count>1048576)return false;
    const U shape=inputs.shape;
    if(!ram.at(shape,0x108) || ram.get(shape)!=0x64706573)return false;
    U mask=ram.get(shape+8)>>16;
    U base=inputs.base,indices=inputs.indices;
    // The original transfer can still be queued or the staging address may
    // hold an older model. Use the verified CMB vertex and index sections.
    const U table=ram.get(sceneMesh+8),material=ram.get(sceneMaterial);
    const auto model=modelAt(shape);
#ifndef __ANDROID__
    ++modelRequests;
    if(model.source)++modelHits;
#endif
    U cmb=model.source?model.address:ram.get(ram.get(table+16)+0x44)-0x44;
    // A shared material can be bound through an instance table whose
    // skeleton slot is not the owning CMB. In that case recover the owner
    // from its material array. Validate both the shape and material offsets.
    if(material && ram.get(cmb)!=0x20626d63 && material>=Memory::base+0x88){
        for(U candidate=material-0x88;candidate>=Memory::base &&
            material-candidate<=65536;candidate-=4){
            if(ram.get(candidate)!=0x20626d63 || ram.get(candidate+8)!=6)continue;
            U mats=ram.get(candidate+40),mesh=ram.get(candidate+48),vatr=ram.get(candidate+56);
            if(mats<68 || mats>material-candidate-12 || mesh<=mats || vatr<=mesh ||
               vatr>=ram.get(candidate+4) || shape<candidate+mesh || shape-candidate>=vatr ||
               ram.get(candidate+mats)!=0x7374616d)continue;
            U at=material-candidate-mats-12;
            if(at%0x15c || at/0x15c>=ram.get(candidate+mats+8))continue;
            cmb=candidate;
            break;
        }
    }
    const U size=ram.get(cmb+4);
    const bool embedded=ram.get(cmb)==0x20626d63 && ram.get(cmb+8)==6 &&
                        size>=68 && ram.at(cmb,size);
    const auto* source=model.source?model.source:(embedded?originalModel(cmb,size):nullptr);
    U indexLimit=0,vertexLimit=0;
    if(embedded){
        const U vatr=ram.get(cmb+56),list=ram.get(cmb+60);
        if(Wide(vatr)+76>list || list>size || ram.get(cmb+vatr)!=0x72746176)return false;
        base=cmb+vatr+76;
        indices=cmb+list;
        vertexLimit=indices-base;
        indexLimit=size-list;
    }
    reason="scene buffer address";
    if((embedded && Wide(start)+indexBytes*count>indexLimit) || !base || !indices || !ram.at(indices,Wide(start)+indexBytes*count))return false;
    Draw d{};
    d.first=U(building.vertices.size());d.count=count;
    d.firstIndex=U(building.indices.size());
    d.marker=marker;
    d.params.flags=1;
    MaterialData data{};
    MaterialEntry entry{};
    if(source && material>=cmb && Wide(material-cmb)+348<=size && assets.data)
        entry=materialFor(Wide(source-assets.data)+material-cmb);
    if(material){
        if(!ram.at(material,0x15c))return false;
        Model binding=model;
        if(!entry.program && assets.data){
            const Model owner=modelRecord(material,348);
            if(owner.source){
                binding=owner;
                entry=materialFor(Wide(owner.source-assets.data)+material-owner.address);
            }
            if(!entry.program)entry=copiedMaterial(ram,material,ram.get(sceneMaterial+8));
            renderEvent(entry.program?RenderJournal::Recovery:RenderJournal::Material,
                        entry.program?"material remapped":"material program",0,material,entry.program);
        }
        const U alpha=ram.get(material+0x130);
        if((alpha&255) && (alpha>>16)==0x204)d.sampling=(alpha>>8)&255;
        const U depth=ram.get(material+0x134);
        if(!(depth&0xff))d.mode=Overlay;
        else if(!(depth&0xff00)){
            switch(ram.get(material+0x13c)){
            case 0x00010302:d.mode=Additive;break;
            case 0x00010300:d.mode=ColorAdd;break;
            case 0x00000306:d.mode=Multiply;break;
            default:d.mode=Translucent;break;
            }
        }
        if(entry.program){
            d.mode=SceneMode(SceneModes+entry.pipeline);
            data.program=entry.program;
            data.alpha=(alpha&255)?(alpha>>16)&7:7;
            data.fragment=(ram.get(material)&1)|((U(entry.lighting)>>7)<<1)|
                          (mask&4?0:0x100)|((entry.lighting&127u)<<9);
            const U polygon=ram.get(material+4);
            if(polygon&0xff00)data.fragment|=polygon&0xffff0000;
            data.blendAlpha=ram.get(material+0x158);
            std::memcpy(data.colors,ram.at(material+0xb4,24),24);
            data.emission=ram.get(material+0xa0);
            data.specular=ram.get(material+0xac);
            std::memcpy(data.diffuse,uniforms[8],16);
            std::memcpy(data.ambient,uniforms[9],16);
            d.params.flags|=materialFlag|(mask&0x40?0:rigidLightFlag);
            d.sampling=(alpha>>8)&255;
        }
        auto wrap=[](U mode){return mode==0x8370?1u:mode==0x812f?2u:mode==0x812d?3u:0u;};
        const U layers=entry.program?ram.get(material+8):U((mask&8) && ram.get(material+8));
        if(layers>3)return false;
        for(U slot=0;slot<layers;++slot){
            auto& layer=data.layers[slot];
            const U sampler=material+16+24*slot;
            const U filters=ram.get(sampler+4),modes=ram.get(sampler+8);
            layer.sampling=(wrap(modes&65535)<<8)|(wrap(modes>>16)<<10);
            if((filters>>16)==0x2601)layer.sampling|=linearFilter;
            if(!slot)d.sampling|=layer.sampling;
            const U transform=ram.get(material+0x58+24*slot);
            layer.sampling|=((transform&255)<<16)|((transform>>16)<<24);
            constexpr U rows[]={10,14,17};
            std::memcpy(layer.matrix,uniforms+rows[slot],48);
            reason="material texture table";
            const U unit=ram.get(sceneMaterial+4);
            const U index=ram.get(sampler)&65535;
            // The empty get-item model deliberately has no image.
            if(index==0xffff)continue;
            // The material and the shape can come from separate archives.
            // Use the bound texture directory when their tables are not
            // contiguous in the live instance.
            const U n=binding.source && binding.address!=cmb?binding.entry.count:
                      table>=unit && (table-unit)%20==0?(table-unit)/20:0;
            if(index>=n || n>4096 || !ram.at(unit,20*n))return false;
            const U info=ram.get(unit+8*n+12*index),dims=ram.get(info+8);
            U src=ram.get(unit+4*(n+index));
            const unsigned char* original=nullptr;
            if(!ram.at(info,20))return false;
            Model images=binding;
            if(!images.source || info<images.address || Wide(info-images.address)+20>images.entry.size){
                const auto owner=modelRecord(info,20);
                if(owner.source)images=owner;
            }
            const U imageBase=images.source?images.address:cmb;
            const U imageSize=images.source?images.entry.size:size;
            const auto* file=images.source?images.source:source;
            const char* preparedKey=nullptr;
            const bool matches=images.index && index<images.entry.count &&
                !std::memcmp(file+ModelIndex::word(file+44)+12+36*index,ram.at(info,20),20);
            if((images.source || embedded) && (!images.index || matches) && ram.get(imageBase+64)){
                Wide offset=Wide(ram.get(imageBase+64))+ram.get(info+16);
                if(offset+ram.get(info)<=imageSize){
                    src=imageBase+U(offset);
                    if(file && textureBytes(dims&65535,dims>>16,ram.get(info+12))<=ram.get(info))
                        original=file+offset;
                }
            }
            if(original && matches)preparedKey=images.index->texture(images.entry,index);
#ifndef __ANDROID__
            ++textureRequests;
            if(preparedKey)++textureHits;
#endif
            // The stock shadow family binds a luminance image as an alpha
            // mask. The compiled combiner also reads t0.a. Without this
            // swizzle the RGBA export makes the whole triangle opaque.
            // Leave the single-stage smoke materials using L8 untouched.
            if(!slot && ram.get(info+12)==0x14016756 &&
               ram.get(material+0x13c)==0x03030302 &&
               ram.get(material+0x120)==3 && ram.get(material+0x124)==0x10000 &&
               ram.get(material+0x128)==0xffff0002)d.sampling|=1u<<12;
            Draw::Constants image{};
            if(!texture(assets,building,ram,src,dims&65535,dims>>16,ram.get(info+12),image,original,preparedKey)){
                if(!original || !preparedKey ||
                   !texture(assets,building,ram,src,dims&65535,dims>>16,ram.get(info+12),image,original)){
                    renderEvent(RenderJournal::Texture,"scene image",0,info,dims,int(ram.get(info+12)));
                    reason="scene texture";
                    return false;
                }
                // The decoded plane lives in this frame. Don't attach compiled mip offsets.
                preparedKey=nullptr;
                renderEvent(RenderJournal::Recovery,"decoded source plane",0,info,dims,int(ram.get(info+12)));
            }
            d.animation[slot]={filters&65535,ram.get(sampler+16),0};
            if(entry.program && preparedKey && usesMips(filters&65535)){
                if(const auto* key=images.index->mip(images.entry,index)){
                    auto& mip=data.mips[slot];
                    Wide bytes{};
                    const auto* pixels=saria_asset(&assets,key,&bytes);
                    const U levels=ram.get(info+4)&65535;
                    if(!pixels || levels<2 || levels>4)return false;
                    U words=0;
                    for(U k=1;k<levels;++k)words+=(image.width>>k)*(image.height>>k);
                    if(bytes!=4*words)return false;
                    mip={preparedTexture|U((pixels-assets.data)/4),words,
                         mipMode(filters&65535,levels),ram.get(sampler+16)};
                }
            }
            data.formats[slot]=ram.get(info+12);
            layer.image=image.texel;
            layer.width=image.width;
            layer.height=image.height;
            if(!slot){
                d.params.texel=image.texel;
                d.params.width=image.width;
                d.params.height=image.height;
            }
        }
    }
    if(entry.program){
        d.palette=U(building.pixels.size())+materialWords;
        building.pixels.resize(d.palette);
        std::memcpy(building.pixels.data()+d.palette-materialWords,&data,sizeof(data));
    }
    // CMB vertex lighting uses material diffuse and ambient plus three
    // directional lights, each with its own diffuse and ambient colors.
    if((mask&2) && material && ram.at(material,0x15c) && (ram.get(material)&0xff00)==0x100){
        d.params.flags|=litFlag|(mask&4?colorFlag:0)|(mask&0x40?0:rigidLightFlag);
        d.palette=U(building.pixels.size())+lightWords;
        building.pixels.resize(d.palette);
        auto* lights=building.pixels.data()+d.palette-lightWords;
        std::memcpy(lights,uniforms+8,32);
    }
    U influences=0;
    if(mask&0x40){
        reason="joint count";
        influences=ram.get(shape+260)&65535;
        d.bones=ram.get(group+12)>>16;
        if(!influences || influences>4 || !d.bones || d.bones>20)return false;
        d.palette=U(building.pixels.size());
        building.pixels.resize(d.palette+d.bones*12);
        std::memcpy(building.pixels.data()+d.palette,uniforms+20,d.bones*48);
    }
    std::memcpy(d.params.projection,uniforms,sizeof(d.params.projection));
    std::memcpy(d.params.model,uniforms+20,sizeof(d.params.model));
    reason="scene vertex data";
    GeometryIndex::Entry primitive{};
    const auto* prepared=model.index?&model.index->geometry:nullptr;
    const bool baked=prepared && indexBytes==2 &&
        prepared->find(model.entry.offset+shape-cmb,start,count,primitive);
#ifdef SARIA_VERIFY_MESH
    std::vector<Vertex> expected;
    const unsigned char* expectedIndices{};
#endif
    // The sky and cloud models have immutable positions but the environment
    // controller repaints the color stream in the live destination buffer.
    // Reconstruct the source-to-local index map once when caching the model.
    const auto bindSky=[&]{
        if(!embedded || !(mask&4) || !inputs.base)return;
        const std::string_view name(reinterpret_cast<const char*>(ram.at(cmb+16,16)),16);
        if(name.find("_tenkyu")==name.npos && name.find("_kumo_")==name.npos)return;
        const U desc=shape+36+28*2;
        if(ram.get(desc+8)!=0x1401)return; // Array of unsigned RGBA bytes
        const float scale=std::bit_cast<float>(ram.get(desc+4));
        const Wide offset=Wide(inputs.offsets[2])+ram.get(desc);
        if(!(scale>0 && scale<=1) || offset>=vertexLimit ||
           !ram.at(inputs.base,vertexLimit))return;
        const auto* stream=source?source+(indices-cmb)+start:ram.at(indices+start,count*indexBytes);
        std::vector<Frame::LiveColor> colors(d.vertexCount);
        for(U i=0;i<count;++i){
            uint16_t id{};
            std::memcpy(&id,stream+indexBytes*i,indexBytes);
            const U local=building.indices[d.firstIndex+i];
            if(local>=colors.size() || offset+4ull*id+4>vertexLimit)return;
            colors[local]={d.first+local,inputs.base+U(offset)+4*id,scale};
        }
        for(auto& color:colors)if(color.address)building.liveColors.push_back(color);
    };
    if(baked){
        if(d.params.width==32 && d.params.height==32 && model.source && size>=32 &&
           !std::memcmp(model.source+16,"gi_ocarina_0_mo",16) &&
           fairyOcarinaSurface(assets,*model.index,primitive,building,d)){
            building.draws.push_back(d);
            return true;
        }
        const auto* vertices=prepared->data+primitive.offset;
        building.vertices.resize(d.first+primitive.vertices);
        auto* out=building.vertices.data()+d.first;
        std::memcpy(out,vertices,primitive.vertices*sizeof(Vertex));
        // Tint and UV transform come from the active material. Skinning
        // matrices remain dynamic and are applied in the vertex shader.
        for(U i=0;i<primitive.vertices;++i){
            auto& v=out[i];
            if(!(mask&4))std::memcpy(v.color,uniforms[8],16);
            const float u=v.uv[0],t=v.uv[1];
            if(!entry.program)for(U k=0;k<2;++k){
                const auto* m=uniforms[10+k];
                v.uv[k]=d.params.width?m[0]*u+m[1]*t+m[3]:0;
            }
            for(U j=0;j<influences;++j)if(v.weights[j] && v.joints[j]>=d.bones)return false;
        }
#ifndef __ANDROID__
        ++geometryHits;
#endif
#ifdef SARIA_VERIFY_MESH
        expected.assign(out,out+primitive.vertices);
        expectedIndices=vertices+primitive.vertices*sizeof(Vertex);
        building.vertices.resize(d.first);
#else
        building.indices.resize(d.firstIndex+count);
        if(!prepared->copyIndices(primitive,building.indices.data()+d.firstIndex))return false;
        d.vertexCount=primitive.vertices;
        bindSky();
        building.draws.push_back(d);
        return true;
#endif
    }
    // Generated buffers and unpacked test fixtures have no archive entry.
    auto read=[&](U id,U attr,U components,float* destination){
        U desc=shape+36+28*attr;
        const U type=ram.get(desc+8)&65535;
        if(!(mask&(1<<attr)) || (ram.get(desc+8)>>16)){
            std::memcpy(destination,ram.at(desc+12,4*components),4*components);
            return true;
        }
        const U bytes=type==0x1406?4:type==0x1402 || type==0x1403?2:1;
        Wide offset=Wide(inputs.offsets[attr])+ram.get(desc)+Wide(id)*components*bytes;
        if((embedded && offset+bytes*components>vertexLimit) || !ram.at(base,offset+bytes*components))return false;
        const auto* data=source?source+(base-cmb)+offset:ram.at(base+U(offset),bytes*components);
        float scale=std::bit_cast<float>(ram.get(desc+4));
        for(U k=0;k<components;++k){
            U v=0;
            std::memcpy(&v,data+k*bytes,bytes);
            switch(type){
            case 0x1400:destination[k]=float(int8_t(v));break;
            case 0x1401:destination[k]=float(v);break;
            case 0x1402:destination[k]=float(int16_t(v));break;
            case 0x1403:destination[k]=float(v);break;
            case 0x1406:destination[k]=std::bit_cast<float>(v);break;
            default:return false;
            }
            destination[k]*=scale;
        }
        return true;
    };
    // Decode each source vertex once per material and pose palette. A
    // 16-bit local index remains sufficient even for a large combined frame.
    std::vector<uint16_t> remap;
    building.indices.reserve(building.indices.size()+count);
    for(U i=0;i<count;++i){
        uint16_t id{};
        const auto* element=source?source+(indices-cmb)+start+indexBytes*i:
                                   ram.at(indices+start+indexBytes*i,indexBytes);
        std::memcpy(&id,element,indexBytes);
        if(id>=remap.size())remap.resize(U(id)+1,UINT16_MAX);
        if(remap[id]!=UINT16_MAX){
            building.indices.push_back(remap[id]);
            continue;
        }
        remap[id]=uint16_t(d.vertexCount++);
        building.indices.push_back(remap[id]);
        Vertex v{};
        float n[3];
        if((mask&2) && (!read(id,1,3,n) || !v.setNormal(n)))return false;
        if(!read(id,0,3,v.position) || !read(id,2,4,v.color))return false;
        if(!(mask&4))std::memcpy(v.color,uniforms[8],16);
        if((mask&16) && !read(id,4,2,v.uv1))return false;
        if(entry.program){
            if((mask&8) && !read(id,3,2,v.uv))return false;
        }else if(d.params.width){
            float uv[2];
            if(!read(id,3,2,uv))return false;
            for(U k=0;k<2;++k){
                const auto* m=uniforms[10+k];
                v.uv[k]=m[0]*uv[0]+m[1]*uv[1]+m[3];
            }
        }
        if(influences){
            float joints[4]{},weights[4]{1,0,0,0};
            if(!read(id,6,influences,joints) || ((mask&128) && !read(id,7,influences,weights)))return false;
            reason="joint weight";
            const float sum=weights[0]+weights[1]+weights[2]+weights[3];
            if(!(sum>0) || !std::isfinite(sum))return false;
            for(U j=0;j<influences;++j){
                if(!(weights[j]>=0 && weights[j]<=sum))return false;
                if(weights[j]==0)continue;
                reason="joint index";
                if(!(joints[j]>=0 && joints[j]<d.bones))return false;
                v.joints[j]=uint8_t(joints[j]);
                v.weights[j]=uint8_t(std::lround(weights[j]*255/sum));
            }
        }
        building.vertices.push_back(v);
    }
#ifdef SARIA_VERIFY_MESH
    if(baked && (expected.size()!=d.vertexCount ||
       std::memcmp(expected.data(),building.vertices.data()+d.first,d.vertexCount*sizeof(Vertex)) ||
       std::memcmp(expectedIndices,building.indices.data()+d.firstIndex,count*2))){
        std::fprintf(stderr,"Geometry mismatch at shape %x, start %x, count %u\n",shape,start,count);
        return false;
    }
#endif
    bindSky();
    building.draws.push_back(d);
    return true;
}
}
namespace saria::port {
namespace {
U packColor(const unsigned char* values,U count){
    U packed=0;
    for(U i=0;i<count;++i){
        float f;
        std::memcpy(&f,values+4*i,4);
        if(std::isfinite(f))packed|=U(std::clamp(f,0.f,1.f)*255.f)<<(i*8);
    }
    return packed;
}
}
// Both the scene and UI call 0x3130a4 in directional mode. Transform
// their lights by the two current basis matrices. The game can inspect
// the resulting direction at +0xd8 after submitting its object.
bool Platform::setLights(U state){
    if(!ram.at(state,0x1a8))return false;
    float a[3][4],b[3][4],rotation[3][3]{};
    std::memcpy(a,ram.at(0x5b5058,48),48);
    std::memcpy(b,ram.at(0x5b5018,48),48);
    for(U i=0;i<3;++i)for(U j=0;j<3;++j)
        for(U k=0;k<3;++k)rotation[i][j]+=a[i][k]*b[k][j];
    for(U i=0;i<3;++i){
        const U source=state+i*0x60;
        auto* direction=uniforms[80+3*i];
        if(ram.get(source+0xd4)==0x3f800000){
            std::memcpy(uniforms+81+3*i,ram.at(source+0x88,32),32);
            float v[3];
            std::memcpy(v,ram.at(source+0xc8,12),12);
            for(U j=0;j<3;++j)
                direction[j]=rotation[j][0]*v[0]+rotation[j][1]*v[1]+rotation[j][2]*v[2];
            // Match the title's sum test, including cancelling components.
            if(std::abs(direction[0]+direction[1]+direction[2])>.001f){
                const float length=std::sqrt(direction[0]*direction[0]+direction[1]*direction[1]+
                                             direction[2]*direction[2]);
                for(U j=0;j<3;++j)direction[j]*=1.f/length;
            }
            direction[3]=1;
        }else{
            direction[0]=direction[1]=0;
            direction[2]=-1;
            direction[3]=std::bit_cast<float>(ram.get(source+0xd4));
        }
        std::memcpy(ram.at(source+0xd8,16),direction,16);
    }
    return true;
}
U Platform::captureFog(){
    if(fog[1] && (!fogOffset || std::memcmp(frame.pixels.data()+fogOffset-1,fog.data(),sizeof(fog)))){
        fogOffset=U(frame.pixels.size())+1;
        frame.pixels.insert(frame.pixels.end(),fog.begin(),fog.end());
    }
    return fog[1]?fogOffset:0;
}
bool Platform::selectFog(U state){
    // The live scene supplies RGB, orientation and a table of 128
    // piecewise-linear segments. No GPU command list is needed.
    const auto* input=ram.at(state,0x88);
    if(!input)return false;
    const U table=ram.get(state+0x80);
    if(!input[10] || !table){fog[1]=0;return true;}
    const auto* values=ram.at(table,512);
    if(!values)return false;
    fog[0]=packColor(input+0x6c,3);
    fog[1]=ram.get(state+0x84)?2:1;
    std::memcpy(fog.data()+2,values,512);
    return true;
}
bool Platform::stageColor(const Context& c){
    // The renderer has already resolved palette animation and environmental
    // overrides for this instance. Retain the actual constant slot.
    if(c.r[14]!=0x3f9f14)return true;
    const U stage=c.r[1],instance=c.r[6],material=ram.get(instance);
    const auto* rgba=ram.at(c.r[2],16);
    if(!rgba || stage>=6 || !ram.at(material,348))return false;
    const U index=ram.get(material+0x124+stage*2)&65535;
    const U ref=ram.get(instance+8)+40*index;
    if(!ram.at(ref,40))return false;
    const U slot=ram.get(ref+36)&65535;
    if(!stage || animatedMaterial!=instance)colorMask=0;
    animatedMaterial=instance;
    if(slot<6){
        liveColors[slot]=packColor(rgba,4);
        colorMask|=1u<<slot;
    }
    return true;
}
bool Platform::updateImage(Frame& model,Draw& draw,MaterialData& data,U slot,U address){
    if(slot>=3)return false;
    auto& layer=data.layers[slot];
    if(!layer.width || !address)return true;
    auto& state=draw.animation[slot];
    const U w=layer.width,h=layer.height,format=data.formats[slot];
    const U bytes=textureBytes(w,h,format);
    const auto* source=ram.at(address,bytes);
    if(!bytes || !source)return false;

    // Animated textures can share a transfer address. Resolve by content
    // on every replacement. Previously submitted frames own their pixels.
    char key[64]{};
    textureKey(key,source,w,h,format);
    Wide size{};
    const auto* prepared=saria_asset(&assets,key,&size);
    if(state.storage>model.atlases.size())return false;
    if(prepared){
        if(size!=4ull*w*h)return false;
        layer.image=preparedTexture|U((prepared-assets.data)/4);
        if(state.storage){
            auto& prior=model.atlases[state.storage-1];
            if(prior){model.atlasWords-=prior->size();prior.reset();}
        }
    }else{
        // A frame or the Vulkan cache can still refer to the last version.
        // Keep only the current immutable image on the model. A packaged
        // replacement can release it without shifting any pose offsets.
        if(!state.storage){
            if(model.atlases.size()>=4096)return false;
            model.atlases.emplace_back();
            state.storage=U(model.atlases.size());
        }
        auto& prior=model.atlases[state.storage-1];
        const size_t other=model.atlasWords-(prior?prior->size():0);
        if(model.pixels.size()+other+size_t(w)*h>4194304)return false;
        auto next=std::make_shared<Atlas>(size_t(w)*h);
        expandPixels(source,w,h,format,reinterpret_cast<unsigned char*>(next->data()));
        if(!prior || *prior!=*next)prior=std::move(next);
        model.atlasWords=other+prior->size();
        layer.image=atlasTexture|(state.storage-1);
    }
    if(!slot)draw.params.texel=layer.image;
    auto& mip=data.mips[slot];
    mip={};
    if(!prepared || !usesMips(state.filter))return true;

    // Only associate lower levels if the replacement is the matching
    // embedded texture. An unrelated upload can have the same base pixels.
    auto it=archives.upper_bound(address);
    if(it==archives.begin())return true;
    --it;
    const auto& archive=it->second;
    ModelIndex::Entry e{};
    const U offset=archive.first+address-it->first;
    if(Wide(address-it->first)+bytes>archive.bytes || !archive.models.find(offset,e))return true;
    const auto* cmb=archive.source+e.offset;
    const auto* table=cmb+ModelIndex::word(cmb+44)+12;
    const U start=ModelIndex::word(cmb+64);
    if(!start)return true;
    for(U i=0;i<e.count;++i){
        const auto* record=table+36*i;
        if(Wide(start)+ModelIndex::word(record+16)!=offset-e.offset ||
           std::strcmp(key,archive.models.texture(e,i)))continue;
        const auto* name=archive.models.mip(e,i);
        if(!name)return true;
        const auto* levels=saria_asset(&assets,name,&size);
        const U n=ModelIndex::word(record+4)&65535;
        if(!levels || n<2 || n>4)return false;
        U words=0;
        for(U j=1;j<n;++j)words+=(w>>j)*(h>>j);
        if(size!=4ull*words)return false;
        mip={preparedTexture|U((levels-assets.data)/4),words,mipMode(state.filter,n),state.bias};
        break;
    }
    return true;
}
bool Platform::updateMaterial(const Context& c){
    // The animation player points to one cached mesh per material. The
    // offsets in its SDK call identify words in the retired command list.
    // Update the actual native data consumed by every primitive of the mesh.
    const auto* r=c.r;
    auto it=models.find(ram.get(r[0]));
    if(it==models.end())return false;
    auto& model=it->second;
    for(auto& draw:model.draws){
        if(!(draw.params.flags&materialFlag))continue;
        U at=draw.palette-materialWords-((draw.params.flags&litFlag)?lightWords:0);
        MaterialData data;
        std::memcpy(&data,model.pixels.data()+at,sizeof(data));
        if(c.svc==UpdateMaterialColors){
            auto* colors=ram.at(r[1],32);
            if(!colors)return false;
            std::memcpy(data.diffuse,colors,16);
            std::memcpy(data.ambient,colors+16,16);
            if(draw.params.flags&litFlag)
                std::memcpy(model.pixels.data()+draw.palette-lightWords,colors,32);
        }else if(c.svc==UpdateMaterialImage){
            // The original animation selects a new address with the same
            // dimensions, texel format and sampler as the owning slot.
            if(!updateImage(model,draw,data,r[5],r[1]))return false;
        }else{
            const U slot=c.svc==UpdateProjector?0:r[1];
            auto* matrix=ram.at(c.svc==UpdateProjector?r[1]:r[2],48);
            if(slot>=3 || !matrix)return false;
            std::memcpy(data.layers[slot].matrix,matrix,48);
        }
        std::memcpy(model.pixels.data()+at,&data,sizeof(data));
    }
    return true;
}
// US games store one material animation track per material ID. A
// texture pattern refers to a file key, not directly to a pixel pointer.
// Resolve the first matching key as the game's pattern player does.
static U patternImage(const Memory& ram,U track,U slot){
    const U count=ram.get(track+0x118),keys=ram.get(track+0x11c),images=ram.get(track+0x120);
    const U index=ram.get(track+0xd0+24*slot)&65535;
    if(index>=count || count>65536 || !ram.at(keys,4*count) || !ram.at(images,4*count))return 0;
    const U key=ram.get(keys+4*index);
    for(U i=0;i<=index;++i)if(ram.get(keys+4*i)==key)return ram.get(images+4*i);
    return 0;
}
bool Platform::animateMesh(Frame& mesh,U material,U track,U state){
    const U count=ram.get(material+8);
    if(count>3 || (track && !ram.at(track,0x124)))return false;
    const auto* active=track?ram.at(track,16):nullptr;
    const auto* env=ram.at(state,0x230);
    const U overrideSlot=env && env[0x1b8]?ram.get(state+0x1bc):~0u;
    const U projector=env && env[0x1b5]?ram.get(state+0x1a8):0;
    for(auto& draw:mesh.draws){
        if(!(draw.params.flags&materialFlag))continue;
        const U base=draw.palette-materialWords-((draw.params.flags&litFlag)?lightWords:0u);
        MaterialData data;
        std::memcpy(&data,mesh.pixels.data()+base,sizeof(data));
        if(active && active[0]){
            std::memcpy(data.diffuse,ram.at(track+16,16),16);
            if(draw.params.flags&litFlag)
                std::memcpy(mesh.pixels.data()+draw.palette-lightWords,data.diffuse,16);
        }
        for(U slot=0;slot<count;++slot){
            auto& layer=data.layers[slot];
            if(active && (active[1+slot] || active[4+slot])){
                if(!uvTransform(track+0x84+24*slot,layer.matrix))return false;
            }
            if(active && active[7+slot]){
                U image=patternImage(ram,track,slot);
                if(image && !updateImage(mesh,draw,data,slot,image))return false;
            }
            // A per-scene texture override follows the animation track,
            // then the dynamic projector has final say over slot zero.
            if(slot==overrideSlot && (ram.get(material+0x58+slot*24)>>16&255)==4)
                std::memcpy(layer.matrix,env+0x200,48);
            if(!slot)layer.sampling=(layer.sampling&0xffffff)|((ram.get(material+0x58)>>16)<<24);
            if(!slot && projector){
                const auto* matrix=ram.at(projector+48,48);
                if(!matrix)return false;
                std::memcpy(layer.matrix,matrix,48);
                layer.sampling=(layer.sampling&0xffffff)|(4u<<24);
            }
        }
        // An image update can grow the pixel vector. Reacquire its base.
        std::memcpy(mesh.pixels.data()+base,&data,sizeof(data));
    }
    return true;
}
// One renderer owns both ordered passes. The first non-empty pass
// materializes the meshes, later calls update only live per-instance data.
bool Platform::drawObject(U renderer,U pass){
    reason="invalid native scene object";
    if(!ram.at(renderer,0x90))return false;
    *ram.at(renderer+0x15,1)=uint8_t(pass);
    const U table=ram.get(ram.get(ram.get(renderer+4)+4)+12),header=ram.get(table);
    if(!ram.at(table,20) || !ram.at(header,16))return false;
    const U count=ram.get(header+8),split=ram.get(header+12)&65535;
    if(count>16384 || split>count)return false;
    if(!(pass?count-split:split))return true;
    const U entries=ram.get(table+16),handles=ram.get(renderer+0x5c),state=ram.get(renderer+16);
    if(!ram.at(entries,12*count) || !ram.at(handles,24*count))return false;
    if(state && !setLights(state))return false;
    auto* initialized=ram.at(renderer+0x14,1);
    if(!*initialized){
        for(U i=0;i<count;++i){
            if(!buildShape(renderer,entries+12*i) || !storeMesh(handles+24*i,0))return false;
        }
        *initialized=1;
    }
    if(!poseScene(renderer))return false;
    reason="invalid native material animation";
    const U tracks=ram.get(ram.get(renderer+12)+4);
    for(U i=0;i<count;++i){
        const U mesh=entries+i*12,id=(ram.get(ram.get(mesh))>>16)&255;
        const U instance=ram.get(ram.get(mesh+8)+12)+id*0x1cc;
        const U material=ram.get(instance),handle=handles+24*i;
        auto model=models.find(handle);
        if(model==models.end() || !ram.at(material,348))return false;
        ram.put(renderer+0x60,handle);
        if(!animateMesh(model->second,material,tracks?tracks+id*0x124:0,state))return false;
    }
    return submitScene(renderer);
}
// The opaque and translucent lists share the same mesh handles. Walk
// the requested half in source order and snapshot overrides per draw.
bool Platform::submitScene(U renderer){
    reason="invalid native scene pass";
    if(!ram.at(renderer,0x90))return false;
    const U table=ram.get(ram.get(ram.get(renderer+4)+4)+12),header=ram.get(table);
    if(!ram.at(table,20) || !ram.at(header,16))return false;
    const U count=ram.get(header+8),split=ram.get(header+12)&65535;
    const U entries=ram.get(table+16),handles=ram.get(renderer+0x5c);
    const U visibility=ram.get(renderer+0x6c),state=ram.get(renderer+16);
    const U animation=ram.get(ram.get(renderer+12)+4);
    if(count>16384 || split>count || (count && !ram.at(entries,count*12)))return false;
    const bool second=*ram.at(renderer+0x15,1)!=0;
    const U end=second?count:split;
    for(U i=second?split:0;i<end;++i){
        const U mesh=entries+i*12,selector=ram.get(mesh);
        if(!ram.at(selector,4))return false;
        const U bits=ram.get(selector),id=(bits>>16)&255;
        const auto* visible=ram.at(visibility+(bits>>24),1);
        if(!visible)return false;
        if(!*visible)continue;
        const U instance=ram.get(ram.get(mesh+8)+12)+id*0x1cc;
        const U material=ram.get(instance);
        if(!ram.at(instance,0x1cc) || !ram.at(material,348) || !ram.at(state,0x234))return false;
        if(ram.get(material)&0xff0000){
            if(!selectFog(state))return false;
        }else fog[1]=0;
        // Environment constants take precedence over the animation
        // track. Slots without either retain their baked material values.
        animatedMaterial=instance;
        colorMask=0;
        const U track=animation+id*0x124;
        for(U slot=0;slot<6;++slot){
            const unsigned char* color=nullptr;
            if(*ram.at(state+4+slot,1))color=ram.at(state+12+16*slot,16);
            else if(animation && ram.at(track,0x124) && *ram.at(track+10+slot,1))
                color=ram.at(track+32+16*slot,16);
            if(color){
                liveColors[slot]=packColor(color,4);
                colorMask|=1u<<slot;
            }
        }
        auto model=models.find(handles+24*i);
        if(model==models.end() || !submitMesh(model->second,instance,state))return false;
    }
    return true;
}
namespace {
bool applyEnvironment(const Memory& ram,U state,Draw& draw,U* words){
    if(!state)return true;
    U index=U(draw.mode)-SceneModes;
    if(index>=materialCount)return false;
    auto selected=materialStates[index];
    U winding=ram.get(state+0x230)&65535;
    if(!winding)winding=ram.get(0x54cc30)&65535;
    if(selected.cull && winding==0x900)selected.cull=2;
    if(*ram.at(state+11,1)){
        // 0x3fad68 disables alpha rejection, selects a separate depth
        // write mask and supplies source-alpha blending to solid draws.
        words[1]=7;
        if(selected.depth)selected.write=*ram.at(state+0x1ba,1)!=0;
        if(!selected.blend){
            selected.blend=1;
            selected.source=6;
            selected.destination=7;
            selected.operation=0;
        }
    }
    if(selected==materialStates[index])return true;
    for(U i=0;i<materialCount;++i)if(selected==materialStates[i]){
        draw.mode=SceneMode(SceneModes+i);
        return true;
    }
    return false;
}
}
bool Platform::storeMesh(U handle,U payload){
    auto* record=ram.at(handle,24);
    if(!record || (!models.contains(handle) && models.size()>=16384))return false;
    // All users of the old display-list payload now operate on the
    // native mesh. Leave its two allocation and data slots empty.
    std::memset(record,0,24);
    ram.put(handle+16,payload);
    // The game may recycle this handle before the frame is submitted.
    // Keep the geometry alive independently of the mutable pose.
    if(!building.draws.empty()){
        building.meshes.push_back(geometryStore.finish(building));
    }
    if(!++meshGeneration)++meshGeneration;
    building.generation=meshGeneration;
    models.insert_or_assign(handle,std::move(building));
    building={};
    return true;
}
bool Platform::meshRequest(Context& c) {
    reason="invalid cached mesh";
    auto* r=c.r;
    if(c.svc==ReleaseMesh){
        auto* record=ram.at(r[0],24);
        if(!record)return false;
        models.erase(r[0]);
        std::memset(record,0,24);
        return true;
    }
    if(c.svc==StoreMesh)return storeMesh(r[0],r[2]);
    U handle=c.svc==PoseMesh?ram.get(r[0]):r[0];
    auto it=models.find(handle);
    if(it==models.end())return false;
    auto& model=it->second;
    if(c.svc==PoseMesh){
        if(r[2]<3 || r[2]>60 || !ram.at(r[1],16*r[2]))return false;
        return applyPose(model,r[8],r[2]/3,ram.at(r[1],16*r[2]));
    }
    U environment{};
#ifdef SARIA_VERIFY_VIEWS
    // The compiled object pass at 0x4528fc passes only the mesh in r0.
    // Its renderer stays in r4, with the same environment pointer as
    // submitScene. Keep the depth mask, winding and blend overrides
    // when comparing this path with the direct Android submission.
    if(r[14]==0x452900){
        if(!ram.at(r[4],0x90))return false;
        environment=ram.get(r[4]+16);
        if(!ram.at(environment,0x234))return false;
    }
#endif
    return submitMesh(model,r[11],environment);
}
bool Platform::submitMesh(Frame& model,U instance,U state){
    if(model.draws.empty())return true;
    if(!frame.shadowStep[3]){
        auto ray=OOT3D::DirectionalShadow::MakeRay(uniforms,uniforms+76,1.f,1.f,{0,0,400,240});
        // The native viewport rotates the two clip axes.
        frame.shadowStep[0]=-ray.step[1];
        frame.shadowStep[1]=-ray.step[0];
        frame.shadowStep[2]=ray.step[2];
        frame.shadowStep[3]=ray.step[3];
    }
    auto& g=model.meshes.front();
    if(!model.liveColors.empty()){
        std::shared_ptr<Geometry> changed;
        for(const auto& tint:model.liveColors){
            const auto* rgba=ram.at(tint.address,4);
            if(!rgba || tint.vertex>=g->vertices.size())return false;
            float color[4];
            for(U k=0;k<4;++k)color[k]=rgba[k]*tint.scale;
            if(!std::memcmp(g->vertices[tint.vertex].color,color,sizeof(color)))continue;
            if(!changed)changed=std::make_shared<Geometry>(*g);
            std::memcpy(changed->vertices[tint.vertex].color,color,sizeof(color));
        }
        if(changed)g=std::move(changed);
    }
    const U viewFog=captureFog();
    const U texel=U(frame.pixels.size());
    if(texel+frame.atlasWords+model.pixels.size()>4194304)return false;
    const U mesh=frame.attachMesh(g);
    if(!mesh)return false;
    frame.pixels.insert(frame.pixels.end(),model.pixels.begin(),model.pixels.end());
    auto submitImage=[&](U& image,U width,U height){
        if(image&preparedTexture)return true;
        if(image&atlasTexture){
            U slot=image&~atlasTexture;
            return slot<model.atlases.size() && frame.attach(model.atlases[slot],width,height,image);
        }
        image+=texel;
        return true;
    };
    for(auto d:model.draws){
        d.mesh=mesh;
        if(!submitImage(d.params.texel,d.params.width,d.params.height))return false;
        if(d.bones || (d.params.flags&(litFlag|materialFlag)))d.params.flags|=(texel+d.palette+1)<<2;
        // The camera and active lights belong to this view. Copy them
        // after the pose update, including for a cached or second-eye draw.
        if(d.params.flags&litFlag){
            auto* lights=frame.pixels.data()+texel+d.palette-lightWords;
            std::memcpy(lights+8,uniforms+80,144);
        }
        if(d.params.flags&materialFlag){
            const U base=materialAt(d.params.flags);
            auto* words=frame.pixels.data()+base;
            std::memcpy(words+cameraIndex,uniforms+4,48);
            std::memcpy(words+viewIndex,uniforms+76,48);
            std::memcpy(words+lightsIndex,uniforms+80,144);
            frame.pixels[base+fogIndex]=viewFog;
            if(!applyEnvironment(ram,state,d,words))return false;
            if(animatedMaterial==instance){
                for(U i=0;i<6;++i)if(colorMask&(1u<<i))frame.pixels[base+4+i]=liveColors[i];
            }
            U at=base+layerStart;
            for(U i=1;i<3;++i){
                auto* layer=frame.pixels.data()+at+layerWords*i;
                if(layer[1] && !submitImage(layer[0],layer[1],layer[2]))return false;
            }
        }
#ifdef SARIA_VERIFY_VIEWS
        d.marker=ram.get(0x54cc4c);
#else
        d.marker=model.generation;
#endif
        std::memcpy(d.params.projection,uniforms,sizeof(d.params.projection));
        frame.draws.push_back(d);
    }
    return true;
}
}
