// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm_layout.hpp"

namespace saria {
// This is a test oracle. It does not present frames or render from packets.
struct DisplayCheck {
    port::UiLayout ui;
    U meshes{},shorts{},indexType{},dynamic{},device{},indexed{},nodes{},uniformCalls{},verifiedUploads{},orderedViews{},viewCount{},transfers{},arrays{},records{},clears{};
    U indexCmd{},indexOffset{},uniformCmd{},row{},rows{};
    bool pendingUi{},pendingUpload{};
    std::array<U,384> upload{};
    Wide digest=14695981039346656037ull;
    void mix(U value){digest=(digest^value)*1099511628211ull;}
    bool observe(port::Platform& app,Context& c,U pc,bool reference){
        auto& mem=app.ram;
        auto* r=c.r;
        if(pendingUpload && !reference){
            if(std::memcmp(app.uniforms+row,upload.data(),16*rows))return false;
            ++verifiedUploads;
            pendingUpload=false;
        }
        switch(pc){
        case 0x141a34:{
            row=r[1];rows=r[2];
            if(pendingUpload || row>=96 || !rows || rows>96-row || !mem.at(r[3],16*rows))return false;
            uniformCmd=mem.get(r[0]+8);
            std::memcpy(upload.data(),mem.at(r[3],16*rows),16*rows);
            mix(row);mix(rows);
            for(U i=0;i<rows*4;i++)mix(upload[i]);
            ++uniformCalls;
            pendingUpload=true;
            break;
        }
        case 0x141ad4:{
            // Check every output, including shader row order and lane reversal,
            // against the compiled SDK's actual result.
            if(!reference || !pendingUpload || !mem.at(uniformCmd,16+rows*16) ||
               mem.get(uniformCmd)!=(row|0x80000000u) || mem.get(uniformCmd+4)!=0xf02c0 ||
               mem.get(uniformCmd+12)!=(((4*rows-1)<<20)|0xf02c1))return false;
            for(U i=0;i<rows*4;i++)
                if(mem.get(uniformCmd+(i?12+4*i:8))!=upload[i^3])return false;
            pendingUpload=false;++verifiedUploads;
            break;
        }
        case 0x132380:{
            if(pendingUi || !port::mmLayout(mem,r[0],ui))return false;
            if(!ui.count){
                // The original SDK still writes a packet for an empty node.
                // Verify its raw count and topology without reading a vertex.
                const U mat=mem.get(ui.obj+0x584);
                if(!mem.at(mat,4) || !mem.at(mem.get(mat),32))return false;
                ui.count=mem.get(mem.get(ui.obj+0x588)+0x244);
                ui.topology=(mem.get(mem.get(mat)+28)&0x20)?4:5;
                ui.base=mem.get(ui.obj+0x60);
            }else if(ui.base!=mem.get(ui.obj+0x60))return false;
            device=mem.get(ui.obj+0x590);
            ++nodes;pendingUi=true;
            mix(ui.base);mix(ui.index);mix(ui.count);mix(ui.topology);mix(ui.bytes);
            break;
        }
        case 0x156f98:{
            const U origin=mem.get(r[13]+4);
            indexType=0x1403;
            if(!pendingUi && (origin==0x5ea1cc || origin==0x5e4218 || origin==0x5e32f8 ||
                              origin==0x5e9210 || origin==0x5e320c || origin==0x5e9124)){
                const bool single=origin==0x5e320c || origin==0x5e9124;
                U primitive=single?r[5]:r[8]+r[5]*8;
                if(!mem.at(primitive,8) || !mem.at(r[4],24))return false;
                device=mem.get(r[4]+0x14);
                if(!mem.at(device,8))return false;
                indexType=mem.get(primitive)&65535;
                if(indexType!=0x1401 && indexType!=0x1403)return false;
                ui={};ui.obj=primitive;ui.topology=4;
                ui.count=mem.get(primitive+4)&65535;
                ui.start=(mem.get(primitive+4)>>16)*2;
                U offset=mem.get(device+4)&0x7fffffff;
                if(offset<0x600000)ui.index=offset+0x1f000000;
                else if(offset>=0x08000000 && offset<0x10000000)ui.index=offset+0xc000000;
                if(!ui.count || ui.count%3 || !ui.index ||
                   !mem.at(ui.index,Wide(ui.start)+ui.count*(indexType==0x1403?2:1)))return false;
                ++meshes;
                if(indexType==0x1403)++shorts;
                pendingUi=true;
                mix(ui.index);mix(ui.start);mix(indexType);mix(ui.count);
            }
            if(!pendingUi && origin==0x1413c0){
                // Immediate geometry uses separate live buffer objects. The
                // compiled caller selected both slots immediately before BL.
                const U node=r[4];
                if(!mem.at(node,0x610))return false;
                ui={};ui.obj=node;
                ui.count=mem.get(node+0x60c);ui.topology=mem.get(node+0x5f6)&65535;
                ui.base=mem.get(node+0x2b4);ui.index=mem.get(node+0x2b8);
                ui.start=r[7];
                if(!ui.count || ui.count>65535 || !mem.at(ui.base,1) ||
                   !mem.at(ui.index,Wide(ui.start)+ui.count*2))return false;
                device=r[6];++dynamic;pendingUi=true;
                mix(ui.base);mix(ui.index);mix(ui.start);mix(ui.topology);mix(ui.count);
            }
            if(!pendingUi || indexCmd || device!=r[0] ||
               r[1]!=ui.topology || r[2]!=ui.count || r[3]!=indexType || mem.get(r[13])!=ui.start)return false;
            indexCmd=mem.get(mem.get(r[0])+8);
            indexOffset=mem.get(r[0]+4);
            if(origin==0x1323f8){
                // 156b98 converts both buffer addresses to physical addresses.
                // 1575e8 publishes the base in units of eight bytes. 157654
                // publishes the relative index offset. Check both independently.
                const U desc=ui.obj+0x60;
                U base=mem.get(desc+0x194)<<3;
                auto physical=[](U a){
                    if(a-0x14000000u<0x8000000u)return a+0xc000000u;
                    if(a-0x1f000000u<0x600000u)return a-0x7000000u;
                    return 0u;
                };
                if((base!=0x18000000 && base!=0x18180000) ||
                   mem.get(desc+0x2fc)!=indexOffset ||
                   (std::bit_cast<int32_t>(ui.count)>=3 &&
                    (!physical(ui.index) || base+indexOffset!=physical(ui.index)))){
                    printf("UI address mismatch base=%x offset=%x stored=%x index=%x vertex=%x voff=%x mode=%x\n",
                        base,indexOffset,mem.get(desc+0x2fc),ui.index,ui.base,mem.get(desc+0x2f8),mem.get(0x6b0818));
                    return false;
                }
            }else if((indexOffset&0x7fffffff)+0xc000000!=ui.index &&
               (indexOffset&0x7fffffff)+0x1f000000!=ui.index)return false;
            indexOffset+=ui.start;
            if(indexType==0x1403)indexOffset|=0x80000000;
            else indexOffset&=0x7fffffff;
            break;
        }
        case 0x157080:
            if(!pendingUi || !indexCmd || !mem.at(indexCmd,96) ||
               mem.get(indexCmd+32)!=indexOffset ||
               mem.get(indexCmd+36)!=0xf0227 || mem.get(indexCmd+40)!=ui.count ||
               mem.get(indexCmd+44)!=0xf0228 || mem.get(indexCmd+56)!=1 ||
               mem.get(indexCmd+60)!=0xf022f ||
               mem.get(indexCmd+16)!=(ui.topology==5?256u:ui.topology==6?512u:ui.topology==4 || ui.topology==0x6010?768u:0u))return false;
            indexCmd=0;pendingUi=false;++indexed;
            break;
        case 0x115a30:
            orderedViews=(orderedViews<<8)|(r[1]&255);
            ++viewCount;mix(r[1]);
            if(reference && !app.finishView(r[1]))return false;
            break;
        case 0x180aec:
            ++transfers;mix(r[0]);mix(r[1]);mix(r[2]);
            if(reference && !app.copyBuffer(r[0],r[1],r[2]))return false;
            break;
        default:return false;
        }
        return true;
    }
    bool checkList(port::Platform& app,U list){
        auto& mem=app.ram;
        if(!list || !mem.at(list,48))return false;
        const U table=mem.get(list+24),count=mem.get(list+32);
        if(!count || count>mem.get(list+28) || count>1024 || !mem.at(table,count*28) ||
           mem.get(list+36) || mem.get(list+40))return false;
        records=count;
        U seen=0,copy=0,vertices=0;
        for(U i=0;i<count;i++){
            U p=table+28*i,src=mem.get(p+4),n=mem.get(p+8);
            switch(mem.get(p)&255){
            case 0:{
                if(copy>=app.copies.size())return false;
                const auto& op=app.copies[copy++];
                if(op.source!=src || op.destination!=n || op.bytes!=mem.get(p+12))return false;
                break;
            }
            case 1:{
                if(!n || (n&7) || n>1024*1024 || !mem.at(src,n))return false;
                // Count explicit draws in the top-level lists. A command-buffer
                // jump is not a draw and nested lists are outside this count.
                for(U k=0;k<n;){
                    U h=mem.get(src+k+4),extra=h>>20&255;
                    U bytes=8+4*((extra+1)&~1u);
                    if(bytes>n-k)return false;
                    for(U j=0;j<=extra;j++){
                        U reg=(h&65535)+(h>>31?j:0),v=mem.get(src+k+(j?4*j+4:0));
                        if(reg==0x228)vertices=v;
                        if(reg==0x22e && v){
                            if(vertices!=6)return false;
                            ++arrays;
                        }
                    }
                    k+=bytes;
                }
                break;
            }
            case 2:++clears;break;
            case 3:{
                U dims=mem.get(p+16);
                if(seen>=viewCount || seen>=4)return false;
                U target=orderedViews>>((viewCount-1-seen)*8)&255;
                if(dims!=(target==1?0x14000f0u:0x19000f0u))return false;
                ++seen;
                break;
            }
            default:return false;
            }
        }
        return seen==viewCount && copy==app.copies.size();
    }
};
}
