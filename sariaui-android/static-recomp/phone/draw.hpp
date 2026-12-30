// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "vertex.hpp"
#include <algorithm>
namespace saria::draw {
struct Mesh {
    std::vector<float> positions,colors;
    std::vector<std::uint16_t> indices;
    U width{},height{},tw{},th{};
    bool blend{};
    std::vector<U> texture,background;
};
struct Pixels {
    std::vector<U> color,depth;
};
bool raster(const Mesh&,const Program&,const std::string&,Pixels&);
struct Renderer {
    U draws{},samples{},lastColor{},stride{},vw{},vh{};
    // Stage the whole list. Commit guest memory only if all draws succeeded.
    struct Batch {
        U address{},zaddr{},bytes{},samples{},draws{},stride{},width{},height{};
        std::vector<unsigned char> color,depth;
        unsigned char *out{},*zout{};
    };
    void commit(const Batch& b) {
        if(!b.draws)return;
        std::memcpy(b.out,b.color.data(),b.bytes);
        std::memcpy(b.zout,b.depth.data(),b.bytes);
        draws+=b.draws;samples+=b.samples;lastColor=b.address;
        stride=b.stride;vw=b.width;vh=b.height;
    }
    const char* reason="Unsupported graphics state";
    // Guest tiled images start at the top, while ES texture and framebuffer rows start at the bottom.
    static U offset(U x,U y,U width) {
        U v=(y/8*width/8+x/8)*64;
        for(U k=0;k<3;k++)v|=(((x>>k)&1)|(((y>>k)&1)<<1))<<(2*k);
        return v;
    }
    static unsigned char* map(std::span<unsigned char> ram,U physical,U bytes) {
        U address;
        if(physical>=0x18000000 && physical<0x18600000 && bytes<=0x18600000-physical)
            address=physical+0x7000000;
        else if(physical>=0x20000000 && physical<0x28000000 && bytes<=0x28000000-physical)
            address=physical-0xc000000;
        else return nullptr;
        U i=address-0x100000;
        return i<=ram.size() && bytes<=ram.size()-i ? ram.data()+i:nullptr;
    }
    bool render(Batch& batch,const Regs& r,std::span<const PicaSetup::Write> previous,
                std::span<const PicaSetup::Write> pending,std::span<unsigned char> ram) {
        reason="Unsupported vertex layout";
        bool textured=(r[0x201]&255)==0x7b;
        if((!textured && (r[0x201]&255)!=0xfb) || (r[0x205]&0xffff0000)!=0x100c0000 ||
           (r[0x208]&0xffff0000)!=(textured?0x10080000u:0x10100000u) || r[0x204]!=0 || r[0x207]!=1 ||
           r[0x22a] || (r[0x25e]>>8&3)!=1 || !r[0x228] || r[0x228]>65535)return false;
        reason="Unsupported texture or color combiner";
        if(textured){
            if((r[0x80]&7)!=1||r[0xc0]!=0xe300e30||r[0xc1]||r[0xc2]!=0x10001||
               r[0xc4]||r[0x8e]!=4||r[0x83]!=6)return false;
        }else if((r[0x80]&7)||r[0xc0]!=0xee00ee0||r[0xc1]||r[0xc2]||r[0xc4])return false;
        for(U i:{0xc8,0xd0,0xd8,0xf0,0xf8})
            if(r[i]!=0xfff0fff||r[i+1]||r[i+2]||r[i+4])return false;
        reason="Unsupported depth or framebuffer state";
        if((r[0x117]>>16&7)!=0 || (r[0x116]&3)!=3 || (r[0x107]!=0x1f11 && r[0x107]!=0xf10) ||
           (r[0x104]&1)||(r[0x105]&1)||(r[0x101]!=0x01010000 && r[0x101]!=0x76760000)||r[0x68]||
           r[0x4d]!=0xbf0000||r[0x4e]||r[0x113]!=15||((r[0x107]&0x1000)&&!(r[0x115]&2)))return false;
        U width=r[0x11e]&2047,height=(r[0x11e]>>12&1023)+1;
        if(!width||width%8||height%8||width>1024)return false;
        Mesh mesh;
        float w=2*f24(r[0x41]),h=2*f24(r[0x43]);
        if(!(w>=1&&h>=1&&w<=width&&h<=height)||w!=std::floor(w)||h!=std::floor(h))return false;
        mesh.width=U(w);mesh.height=U(h);
        reason="Invalid graphics buffer";
        U bytes=width*height*4;
        auto color=map(ram,(r[0x11d]&0xfffffff)*8,bytes);
        auto depth=map(ram,(r[0x11c]&0xfffffff)*8,bytes);
        U base=(r[0x200]&0x1fffffff)*8;
        bool wide=r[0x227]>>31;
        auto indices=map(ram,base+(r[0x227]&0x7fffffff),r[0x228]*(1+wide));
        if(!color||!depth||!indices)return false;
        if(batch.draws && (batch.address!=r[0x11d]*8 || batch.zaddr!=r[0x11c]*8 ||
           batch.bytes!=bytes || batch.stride!=width))return false;
        if(!batch.draws) {
            batch.out=color;batch.zout=depth;batch.address=r[0x11d]*8;batch.zaddr=r[0x11c]*8;
            batch.bytes=bytes;batch.stride=width;batch.width=mesh.width;batch.height=mesh.height;
            batch.color.assign(color,color+bytes);batch.depth.assign(depth,depth+bytes);
        }
        color=batch.color.data();depth=batch.depth.data();
        mesh.blend=r[0x101]==0x76760000;
        if(mesh.blend) {
            mesh.background.resize(w*h);
            for(U y=0;y<mesh.height;y++)for(U x=0;x<mesh.width;x++) {
                U pixel;std::memcpy(&pixel,color+offset(x,height-1-y,width)*4,4);
                mesh.background[y*mesh.width+x]=__builtin_bswap32(pixel);
            }
        }
        if(textured){
            mesh.tw=r[0x82]>>16&2047;mesh.th=r[0x82]&2047;
            if(!mesh.tw||!mesh.th||(mesh.tw|mesh.th)&7)return false;
            auto data=map(ram,r[0x85]*8,mesh.tw*mesh.th*2);
            if(!data)return false;
            mesh.texture.resize(mesh.tw*mesh.th);
            for(U y=0;y<mesh.th;y++)for(U x=0;x<mesh.tw;x++) {
                std::uint16_t pixel;
                std::memcpy(&pixel,data+2*offset(x,mesh.th-1-y,mesh.tw),2);
                U value=0;
                for(U i=0;i<4;i++)value|=((pixel>>(12-4*i))&15)*17u<<(8*i);
                mesh.texture[y*mesh.tw+x]=value;
            }
        }
        U count=0;
        for(U i=0;i<r[0x228];i++){
            U j=indices[i];
            if(wide)j=indices[2*i]+256*indices[2*i+1];
            mesh.indices.push_back(j);count=std::max(count,j+1);
        }
        auto pp=map(ram,base+r[0x203],12*count),cp=map(ram,base+r[0x206],(textured?8:16)*count);
        if(!pp||!cp)return false;
        mesh.positions.resize(3*count);mesh.colors.resize(4*count);
        std::memcpy(mesh.positions.data(),pp,12*count);if(textured) {
            for(U i=0;i<count;++i) {
                std::memcpy(mesh.colors.data()+4*i,cp+8*i,8);
                mesh.colors[4*i+3]=1;
            }
        }else std::memcpy(mesh.colors.data(),cp,16*count);
        reason="Unsupported vertex shader";
        Program program;
        if(!program.upload(previous)||!program.upload(pending))return false;
        Translator t(program,r[0x2b0]);
        auto source=t.shader(r);
        if(source.empty())return false;
        reason="OpenGL ES draw failed";
        Pixels result;
        if(!raster(mesh,program,source,result))return false;

        for(U y=0;y<mesh.height;y++)for(U x=0;x<mesh.width;x++) {
            U i=y*mesh.width+x,j=offset(x,height-1-y,width)*4;
            if(!(result.depth[i]>>24))continue;
            U rgba=__builtin_bswap32(result.color[i]);
            std::memcpy(color+j,&rgba,4);
            if(r[0x107]&0x1000)std::memcpy(depth+j,&result.depth[i],3);
            ++batch.samples;
        }
        ++batch.draws;
        reason=nullptr;
        return true;
    }
};
}
