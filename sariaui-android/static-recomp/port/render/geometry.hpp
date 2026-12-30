// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../frame.hpp"
#include <unordered_map>

namespace saria::port {
// Transient data grows up from each buffer's start. Immutable models grow
// down from its end. A slot in bases is valid until the next placement.
class GeometryCache {
    static constexpr U mib=1024*1024;
public:
    static constexpr U vertexAt=mib,indexAt=14*mib,pixelsAt=16*mib;
    static constexpr U maxVertices=(indexAt-vertexAt)/sizeof(Vertex);
    static constexpr U maxIndices=(pixelsAt-indexAt)/sizeof(uint16_t);
    struct Base {U vertex{},index{};};
    Base operator[](U mesh)const{return bases[mesh];}
    void clear(){resident.clear();vertexUsed=indexUsed=0;}

    // Place only after the previous submission fence has signalled. A
    // reset invalidates all offsets, so retry the whole frame before
    // writing anything. This also rejects an oversized single frame.
    template<class Upload>
    bool place(const Frame& frame,Upload upload,U vertexLimit=maxVertices,U indexLimit=maxIndices){
        if(frame.vertices.size()>vertexLimit || frame.indices.size()>indexLimit)return false;
        const U availableVertices=vertexLimit-U(frame.vertices.size());
        const U availableIndices=indexLimit-U(frame.indices.size());
        if(vertexUsed>availableVertices || indexUsed>availableIndices)clear();
        bases.resize(frame.meshes.size()+1);
        for(int attempt=0;attempt<2;++attempt){
            pending.clear();
            U slot=1;
            for(const auto& g:frame.meshes){
                if(!g || g->vertices.empty() || g->indices.empty()){clear();return false;}
                auto it=resident.find(g.get());
                if(it!=resident.end() && !it->second.owner.expired()){
                    bases[slot++]=it->second.base;
                    continue;
                }
                if(g->vertices.size()>availableVertices-vertexUsed ||
                   g->indices.size()>availableIndices-indexUsed)break;
                vertexUsed+=U(g->vertices.size());
                indexUsed+=U(g->indices.size());
                const Base base{vertexLimit-vertexUsed,indexLimit-indexUsed};
                resident.insert_or_assign(g.get(),Cached{g,base});
                pending.push_back(slot);
                bases[slot++]=base;
            }
            if(slot==bases.size()){
                for(U i:pending)upload(*frame.meshes[i-1],bases[i]);
                return true;
            }
            clear();
        }
        return false;
    }
private:
    struct Cached {std::weak_ptr<const Geometry> owner; Base base;};
    std::unordered_map<const Geometry*,Cached> resident;
    std::vector<Base> bases;
    std::vector<U> pending;
    U vertexUsed{},indexUsed{};
};
}
