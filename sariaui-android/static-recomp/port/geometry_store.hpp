// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "frame.hpp"
#include <cstring>
#include <string_view>
#include <unordered_map>

namespace saria::port {
// Several live model handles can describe the same mesh. Only the finished
// vertex/index data is immutable. Poses, colors and materials stay per handle.
// No address in this index refers back into the title's heap.
class GeometryStore {
    using Entry=std::weak_ptr<const Geometry>;
    std::unordered_multimap<size_t,Entry> entries;
    size_t nextSweep=256;
    template<class T>
    static std::string_view bytes(const std::vector<T>& v){
        if(v.empty())return {};
        return {reinterpret_cast<const char*>(v.data()),v.size()*sizeof(T)};
    }
public:
    void trim(){
        std::erase_if(entries,[](const auto& entry){return entry.second.expired();});
        entries.rehash(entries.size());
        nextSweep=entries.size()+256;
    }
    std::shared_ptr<const Geometry> finish(Geometry& source){
        if(entries.size()>=nextSweep)trim();
        const auto vertices=bytes(source.vertices),indices=bytes(source.indices);
        const auto hash=std::hash<std::string_view>{};
        const size_t key=hash(vertices)^(hash(indices)*0x9e3779b9u);
        const auto range=entries.equal_range(key);
        for(auto it=range.first;it!=range.second;){
            auto mesh=it->second.lock();
            if(!mesh){it=entries.erase(it);continue;}
            if(vertices==bytes(mesh->vertices) && indices==bytes(mesh->indices)){
                // Leave no second copy in the model's inherited vectors.
                source=Geometry{};
                return mesh;
            }
            ++it;
        }
        auto mesh=std::make_shared<Geometry>(std::move(source));
        entries.emplace(key,mesh);
        return mesh;
    }
};
}
