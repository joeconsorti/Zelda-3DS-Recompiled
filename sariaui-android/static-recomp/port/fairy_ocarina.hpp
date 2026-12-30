// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstring>
#include "models.hpp"
#include "../offline/assets.hpp"

namespace saria::port {
// The gift's solid parts have only a repeating A8 noise plane. Its own
// archive also contains the painted instrument, with different UV seams.
// Use that matched UV/position pair, never the noise coordinates on RGB.
// Keep the original rigid pose, material lights, highlight and effect pass.
inline bool fairyOcarinaSurface(const Assets& assets,const ModelIndex& index,
                               const GeometryIndex::Entry& source,Frame& frame,Draw& draw){
    const auto& geo=index.geometry;
    if(draw.palette<materialWords || draw.palette>frame.pixels.size() ||
       index.count!=3 || geo.count!=8 || draw.bones || draw.count!=source.count ||
       !(draw.params.flags&materialFlag) || (draw.params.flags&litFlag) ||
       draw.params.width!=32 || draw.params.height!=32)return false;
    // Retain five independently submitted handles. The first two cover
    // the mouthpiece and the next three cover the body, in triangle units.
    constexpr U original[]={3,9,87,114,99};
    constexpr U begin[]={0,3,0,162,375},end[]={3,30,162,375,564};
    unsigned part=0;
    for(;part<5;++part){
        const auto e=geo.get(part);
        if(e.count!=original[part])return false;
        if(e.key()==source.key())break;
    }
    if(part==5 || geo.get(6).count!=30 || geo.get(7).count!=564)return false;
    const auto surface=geo.get(part<2?6:7);
    if(draw.firstIndex!=frame.indices.size() || draw.first!=frame.vertices.size() ||
       frame.indices.size()+end[part]-begin[part]>1048576 ||
       frame.vertices.size()+surface.vertices>1048576)return false;
    const auto key=index.texture(index.get(2),0);
    if(!key || std::strcmp(key,"@rgba/83636754/64x64/058c9b94f6d8b1c5"))return false;
    Wide size=0;
    const auto* pixels=saria_asset(&assets,key,&size);
    if(!pixels || size!=64*64*4 || surface.vertices>136)return false;
    uint16_t indices[564];
    if(!geo.copyIndices(surface,indices))return false;
    const U at=draw.palette-materialWords;
    MaterialData material;
    std::memcpy(&material,frame.pixels.data()+at,sizeof material);
    if(material.formats[0]!=0x14016757 || material.program!=1)return false;
    auto& layer=material.layers[0];
    layer.image=draw.params.texel=preparedTexture|U((pixels-assets.data)/4);
    layer.width=layer.height=draw.params.width=draw.params.height=64;
    material.formats[0]=0x83636754;
    material.mips[0]={};
    // Preserve detail on the unlit side of the instrument in the close-up.
    material.emission=0x00303030;
    std::memcpy(frame.pixels.data()+at,&material,sizeof material);
    draw.count=end[part]-begin[part];
    // Every draw owns local indices. Compact each slice independently so
    // no draw advertises more vertices than it actually references.
    uint16_t remap[136]{};
    draw.vertexCount=0;
    for(U i=begin[part];i<end[part];i++){
        const auto id=indices[i];
        if(!remap[id]){
            Vertex vertex;
            std::memcpy(&vertex,geo.data+surface.offset+id*sizeof(Vertex),sizeof vertex);
            vertex.color[3]=1;
            frame.vertices.push_back(vertex);
            remap[id]=++draw.vertexCount;
        }
        frame.indices.push_back(remap[id]-1);
    }
    return true;
}
}
