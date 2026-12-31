// SPDX-License-Identifier: GPL-2.0-or-later
#include "mm_sprites.hpp"
#include <cassert>
static void checkMenuSprite(saria::port::Memory& mem){
    using namespace saria;
    using namespace port;
    static_assert(MmSprites::textureFormat(0x1906,0x1401)==0x14016757);
    static_assert(MmSprites::textureFormat(0x1908,0x8033)==0x80336752);
    static_assert(MmSprites::textureFormat(0x1909,0x6761)==0x67616756);
    static_assert(MmSprites::textureFormat(0x190a,0x1401)==0x14016758);
    static_assert(MmSprites::textureFormat(0x675a,0x1401)==0x675a);
    static_assert(MmSprites::textureFormat(0x675b,0x1401)==0x675b);
    static_assert(MmSprites::textureFormat(0x6754,0x8363)==0x83636754);
    // One textured quad, matching the 512x256 RGB565 Masks menu batch.
    constexpr U batch=0x14080000, desc=0x14081000, data=0x14100000;
    U regs[]={0,0,desc,1};
    mem.put(desc,data); mem.put(desc+4,512); mem.put(desc+8,256);
    mem.put(desc+12,0x1907); mem.put(desc+16,0x8363);
    mem.put(batch+0xc3c,1); mem.put(batch+0xd44,0x100);
    mem.put(data,0x07e0f800);
    MmSprites sprites;
    Frame out;
    sprites.prepare(mem,regs);
    assert(!sprites.current.source && sprites.pending.format==0x83636754);
    sprites.current=sprites.pending;
    assert(sprites.submit(mem,out,batch));
    assert(out.draws.size()==1 && out.vertices.size()==6);
    assert(out.images.size()==1 && out.pixels.size()==512*256);
    assert(out.pixels[0]==0xff0000ff && out.pixels[1]==0xff00ff00);
    assert(sprites.submit(mem,out,batch) && out.images.size()==1);
    mem.put(desc+12,0x1906); // RGB565 is still invalid with alpha only.
    sprites.prepare(mem,regs);
    sprites.current=sprites.pending;
    assert(!sprites.submit(mem,out,batch) && out.draws.size()==2);
    puts("Menu sprite RGB565, caching and invalid pair checks passed");
}
static void checkSpriteTint(saria::port::Memory& mem){
    using namespace saria;
    using namespace port;
    constexpr U base=0x14084000;
    MmSprites sprites;
    sprites.current={0x14100000,8,8,0x83636754};
    mem.put(base+0xc3c,1);
    mem.put(base+0xe4,std::bit_cast<U>(1.f));
    const auto submit=[&](U mode,U color){
        Frame batch;
        sprites.modulate=color;
        mem.put(base+0xd44,0x100|(mode<<24));
        assert(sprites.submit(mem,batch,base));
        assert(batch.vertices.size()==6);
        return batch.vertices;
    };
    // Actual mode and color at submission 665. The next batch is hearts.
    for(U mode:{1u,13u,12u}){
        for(const auto& v:submit(mode,0xff06ff00)){
            assert(v.color[0]==0 && v.color[1]==1 && v.color[3]==1);
            assert(std::abs(v.color[2]-6.f/255)<.00001f);
        }
    }
    for(auto v:submit(1,0xffffffff))for(float f:v.color)assert(f==1.f);
    for(auto v:submit(0,0xff06ff00))for(float f:v.color)assert(f==1.f);
    // A fade multiplies, rather than replacing, the per-vertex alpha.
    mem.put(base+0xe4,std::bit_cast<U>(-3.f));
    for(U i=0;i<4;++i)mem.put(base+0x638+48+4*i,std::bit_cast<U>(.5f));
    for(auto v:submit(1,0x8000ffff)){
        assert(v.color[0]==.5f && v.color[1]==.5f && v.color[2]==0.f);
        assert(std::abs(v.color[3]-64.f/255)<.00001f);
    }
    puts("Sprite constants, vertex colors, fades and adjacent batch reset passed");
}
static void checkUploads(saria::port::Memory& mem){
    using namespace saria;
    using namespace port;
    constexpr U source=0x14180000;
    MmInterface ui;
    Frame f;
    f.images.push_back({source,8,8,2,0x14016756});
    f.pixels.resize(68,0x12345678);
    std::vector<Platform::Copy> copies={{source-1,0,1},{source+64,0,4},{source+2,0,0}};
    assert(ui.finishUploads(mem,f,copies));
    assert(f.pixels[2]==0x12345678);
    mem.put(source,0x12345678);
    copies.push_back({source-4,0,8});
    assert(ui.finishUploads(mem,f,copies));
    assert(f.pixels[2]==0xff787878 && f.pixels[3]==0xff565656);
    assert(f.pixels[1]==0x12345678 && f.pixels[66]==0x12345678);
    f.images[0].offset=10;
    assert(!ui.finishUploads(mem,f,copies));
    // The same allocation can be repopulated in a later frame. A new byte
    // in the final tile must invalidate the decoded image, including when
    // it arrives during the transfer drain rather than an image bind.
    constexpr U handle=0x14181000, tex=0x14182000;
    mem.put(handle+24,tex);mem.put(handle+28,16|(16<<16));mem.put(handle+36,7);
    mem.put(tex,0x01020304);mem.put(tex+252,0x11223344);
    auto image=[&]{
        Frame view;
        Draw::Constants dst{};
        U sampling=0;
        assert(ui.image(mem,view,handle,dst,sampling));
        assert(view.images.size()==1&&view.pixels.size()==256);
        return view;
    };
    auto first=image();
    auto repeated=image();
    assert(first.pixels==repeated.pixels);
    mem.put(tex+252,0xaabbccdd);
    std::vector<Platform::Copy> tail={{tex+255,0,1}};
    assert(ui.finishUploads(mem,repeated,tail));
    assert(first.pixels!=repeated.pixels && repeated.pixels==image().pixels);
    assert(first.pixels.back()==0xff111111 && repeated.pixels.back()==0xffaaaaaa);
    puts("UI transfer bounds, overlaps, reused handles and final-tile changes passed");
}
int main(){
    using namespace saria;
    using namespace port;
    Memory mem;
    assert(mem.resize(true,0x800000));
    checkMenuSprite(mem);
    checkSpriteTint(mem);
    checkUploads(mem);
    constexpr U node=0x14735804, first=0x14735330, second=0x14735580;
    constexpr U mat=0x14001000, inst=0x14002000, desc=0x14003000;
    constexpr U vertex=0x14004000, index=0x14005000, plane=node+0x60;
    UiLayout ui{};
    const char* failure=nullptr;
    MmInterface renderer;
    Frame frame;
    float uniforms[96][4]{};
    assert(!mmLayout(mem,node,ui,&failure));
    mem.put(node+0x588,inst);
    for(U count:{0u,1u,2u,~0u}){
        mem.put(inst+0x244,count);
        ui.count=15;
        assert(mmLayout(mem,node,ui) && ui.obj==node && !ui.count);
        assert(renderer.submit(mem,frame,node,uniforms));
        assert(frame.draws.empty() && frame.vertices.empty() && frame.pixels.empty());
    }
    mem.put(inst+0x244,3);
    assert(!mmLayout(mem,node,ui,&failure) && !strcmp(failure,"UI material"));
    mem.put(node+0x584,mat);
    mem.put(mat,desc); mem.put(desc+28,0x100); mem.put(desc+12,48);
    mem.put(inst+0x244,48);
    mem.put(mat+0x1f8,vertex); mem.put(mat+0x1fc,index);
    mem.put(vertex+0x1c,0x14730210);
    mem.put(index+0x14,1); mem.put(index+0x18,first); mem.put(index+0x1c,second);
    mem.put(plane+4,first); mem.put(plane+0x194,0x18000000>>3);
    mem.put(plane+0x2fc,first-0xc000000);
    mem.put(desc+28,0x120); mem.put(inst+0x244,4);
    assert(!mmLayout(mem,node,ui,&failure) && !strcmp(failure,"UI primitive count"));
    mem.put(desc+28,0x100); mem.put(inst+0x244,48);
    assert(mmLayout(mem,node,ui) && ui.index==first);
    mem.put(plane+0x2fc,second-0xc000000);
    assert(mmLayout(mem,node,ui) && ui.index==second && ui.count==48);
    mem.put(second+92,48u<<16);
    assert(!mmLayout(mem,node,ui,&failure) && !strcmp(failure,"UI index outside plane"));
    mem.put(second+92,47u<<16);
    assert(mmLayout(mem,node,ui));
    // A strip may have a non-multiple-of-three length. Preserve its
    // vertex order and the retained plane, even after a zero-count draw.
    for(uint16_t i=0;i<13;++i){
        float position=i+1;
        memcpy(mem.at(second+2*i,2),&i,2);
        memcpy(mem.at(ui.base+12*i,4),&position,4);
    }
    for(U count:{13u,0u,13u}){
        mem.put(inst+0x244,count);
        assert(renderer.submit(mem,frame,node,uniforms));
    }
    assert(frame.draws.size()==2 && frame.vertices.size()==26);
    for(U i=0;i<2;++i){
        assert(frame.draws[i].count==13 && frame.draws[i].first==13*i);
        assert(!(frame.draws[i].params.flags&2));
        for(U j=0;j<13;++j)assert(frame.vertices[13*i+j].position[0]==j+1);
    }
    mem.put(index+0x14,0);
    assert(!mmLayout(mem,node,ui));
    mem.put(index+0x14,1);
    mem.put(plane+0x2fc,second-0xc000000+4);
    assert(!mmLayout(mem,node,ui));
    // Great Fairy, submission 25468. The final bridge in a full strip
    // refers to the next quad, which does not exist. The retained plane
    // must stay untouched and all 128 visible triangles must survive.
    constexpr U full=0x14020000, vertices=0x14024000;
    mem.put(vertex+0x1c,vertices);mem.put(index+0x1c,full);
    mem.put(plane+0x2fc,full-0xc000000);
    mem.put(desc+28,0x3c0);mem.put(desc+12,256);mem.put(inst+0x244,384);
    auto element=[&](U at,uint16_t value){memcpy(mem.at(full+2*at,2),&value,2);};
    for(U i=0;i<64;++i){
        U j=6*i;
        for(U v:{0u,2u,1u,3u,3u,4u})element(j++,4*i+v);
    }
    for(U i=0;i<256;++i){
        const float x=float(i);
        memcpy(mem.at(vertices+12*i,4),&x,4);
    }
    Frame fountain;
    assert(renderer.submit(mem,fountain,node,uniforms));
    assert(fountain.draws.size()==1 && fountain.vertices.size()==384);
    for(U i=0;i<384;++i){
        const U raw=mem.get(full+2*i)&65535;
        assert(fountain.vertices[i].position[0]==(i==383?255:raw));
    }
    assert((mem.get(full+766)&65535)==256);
    element(381,254);
    assert(!mmLayout(mem,node,ui));
    element(381,255);element(383,257);
    assert(!mmLayout(mem,node,ui));
    element(383,256);mem.put(desc+28,0x3e0);
    assert(!mmLayout(mem,node,ui));
    mem.put(desc+28,0x3c0);mem.put(inst+0x244,385);
    assert(!mmLayout(mem,node,ui));
    puts("UI binding and 384-index fountain strip tests passed");
}
