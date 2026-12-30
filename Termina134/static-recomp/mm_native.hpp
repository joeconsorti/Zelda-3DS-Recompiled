// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm_scene.hpp"
#include "mm_post.hpp"
#include "mm_sprites.hpp"
namespace saria::port {
// 0x5eacf4 provides the mesh ordinal and first pose-group ordinal. The
// visibility walk may skip an arbitrary number of these entries. Check
// both independent handle arrays instead of advancing a global cursor.
struct MmNative {
    MmScene scene;
    MmPost post;
    MmInterface ui;
    MmSprites sprites;
    // Memory fills have no mesh or material. Read the color from the live
    // display queue before PresentFrame retires it. Ignore depth, transfer
    // and lower-display records. The guest uses 32-bit RGBA for this target.
    static U upperClear(const Memory& ram){
        const U list=ram.get(0x7b279c);
        if(!list || !ram.at(list,48))return 0;
        const U table=ram.get(list+24),count=ram.get(list+32);
        if(!table || !count || count>1024 || count>ram.get(list+28) ||
           !ram.at(table,count*28))return 0;
        U color=0;
        for(U i=0;i<count;++i){
            const U record=table+28*i;
            if((ram.get(record)&255)!=2)continue;
            for(U slot:{record+4,record+16}){
                if(ram.get(slot)==0x1f237fc0 && ram.get(slot+8)==0x010c8000)
                    color=ram.get(slot+4)&0xffffff00;
            }
        }
        return color;
    }
    struct Binding {U object,mesh,first;};
    std::unordered_map<U,Binding> groups;
    U meshes{},interfaces{},failed{},prepared{},selected{},objects{};
    U instance{},current{},first{};
    const char* problem="";
    bool fail(const char* msg){problem=msg;++failed;return false;}
    bool handle(Platform& p,const Context& c,U op){
        auto& mem=p.ram;
        const auto* r=c.r;
        switch(op){
        case StoreMesh:{
            if(!mem.at(r[0],0x160) || !mem.at(r[1],12))return fail("renderer");
            const U base=mem.get(r[0]+0x158),index=r[2];
            const U key=base+28*index;
            if(index>=mem.get(r[0]+0x38) || !mem.at(key,28))return fail("mesh handle");
            // Multiple renderer instances can share a single model and its handles.
            groups[key]={mem.get(r[0]+4),r[1],r[3]};
            ++prepared;return true;
        }
        case SelectMaterial:{
            instance=r[6];
            if(!mem.at(instance,12) || !mem.at(mem.get(instance),364))return fail("material selection");
            ++selected;return true;
        }
        case DrawObject:{
            auto it=groups.find(r[1]);
            if(it==groups.end() || it->second.object!=mem.get(r[7]+4) || it->second.mesh!=r[10])
                return fail("object handle");
            auto& b=it->second;
            const U materialId=(mem.get(mem.get(b.mesh))>>16)&255;
            const U ref=mem.get(mem.get(b.mesh+8)+8)+12*materialId;
            if(ref!=instance)return fail("material mismatch");
            current=b.mesh;first=b.first;
            ++objects;return true;
        }
        case EmitMesh:{
            if(current!=r[10] || r[1]!=mem.get(r[7]+0x15c)+28*(first+r[5]))return fail("group handle");
            if(!scene.submit(mem,p.frame,r[7],current,r[5],p.uniforms))return fail(scene.failure);
            ++meshes;return true;
        }
        case DrawUi:{
            const auto missing=ui.uncompiled;
            if(!ui.submit(mem,p.frame,r[4],p.uniforms))return fail(ui.failure);
            if(missing!=ui.uncompiled)p.renderEvent(RenderJournal::Material,"UI program",c.fault_pc,r[4]);
            ++interfaces;return true;}
        default:return fail("unrecognized submit");
        }
    }
};
}
